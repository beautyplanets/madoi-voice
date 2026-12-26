// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "renderhost.h"

#include "pluginterfaces/vst/vstspeaker.h"

#include <cstring>
#include <cwctype>
#include <filesystem>

namespace MadoiRender {

namespace fs = std::filesystem;
using MadoiHost::MemoryStream;

namespace {
using InitFunc = bool (PLUGIN_API*) ();
using FactoryFunc = IPluginFactory* (PLUGIN_API*) ();

template <class T>
void releaseAndNull (T*& p)
{
	if (p)
	{
		p->release ();
		p = nullptr;
	}
}

std::wstring lower (std::wstring s)
{
	for (auto& c : s) c = static_cast<wchar_t> (towlower (c));
	return s;
}
} // namespace

std::wstring widen (const char* s)
{
	int n = MultiByteToWideChar (CP_UTF8, 0, s, -1, nullptr, 0);
	std::wstring w (n > 0 ? n - 1 : 0, L'\0');
	if (n > 1) MultiByteToWideChar (CP_UTF8, 0, s, -1, w.data (), n);
	return w;
}

std::wstring fromTChar (const TChar* s)
{
	std::wstring w;
	for (; s && *s; ++s) w.push_back (static_cast<wchar_t> (*s));
	return w;
}

std::string toUtf8 (const std::wstring& w)
{
	int n = WideCharToMultiByte (CP_UTF8, 0, w.c_str (), -1, nullptr, 0, nullptr, nullptr);
	std::string s (n > 0 ? n - 1 : 0, '\0');
	if (n > 1) WideCharToMultiByte (CP_UTF8, 0, w.c_str (), -1, s.data (), n, nullptr, nullptr);
	return s;
}

RenderPlugin::RenderPlugin () : hostApp_ (new MadoiHost::HostApplication)
{
	frame_.transfer = &transfer_;
}

RenderPlugin::~RenderPlugin ()
{
	close ();
	if (module_)
	{
		releaseAndNull (factory_);
		if (auto exitDll = reinterpret_cast<InitFunc> (GetProcAddress (module_, "ExitDll"))) exitDll ();
		FreeLibrary (module_);
		module_ = nullptr;
	}
	hostApp_->release ();
}

bool RenderPlugin::openModule (const std::wstring& pathIn, std::wstring& err)
{
	fs::path p (pathIn);
	std::error_code ec;
	if (fs::is_directory (p, ec)) p = p / L"Contents" / L"x86_64-win" / p.filename ();
	if (!fs::is_regular_file (p, ec))
	{
		err = L"プラグインのファイルが見つかりません: " + p.wstring ();
		return false;
	}
	// プラグインが同じフォルダの DLL を探せるように
	module_ = LoadLibraryExW (p.c_str (), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
	if (!module_)
	{
		err = L"DLL を読み込めません (エラー " + std::to_wstring (GetLastError ()) + L"): " + p.wstring ();
		return false;
	}
	if (auto init = reinterpret_cast<InitFunc> (GetProcAddress (module_, "InitDll")))
	{
		if (!init ())
		{
			err = L"InitDll が失敗しました";
			return false;
		}
	}
	auto getFactory = reinterpret_cast<FactoryFunc> (GetProcAddress (module_, "GetPluginFactory"));
	factory_ = getFactory ? getFactory () : nullptr;
	if (!factory_)
	{
		err = L"VST3 プラグインではありません(GetPluginFactory がない)";
		return false;
	}
	return true;
}

std::vector<ClassEntry> RenderPlugin::classes () const
{
	std::vector<ClassEntry> list;
	if (!factory_) return list;
	IPluginFactory2* f2 = nullptr;
	{
		void* obj = nullptr;
		if (factory_->queryInterface (IPluginFactory2::iid, &obj) == kResultOk) f2 = static_cast<IPluginFactory2*> (obj);
	}
	for (int32 i = 0; i < factory_->countClasses (); ++i)
	{
		PClassInfo info;
		if (factory_->getClassInfo (i, &info) != kResultOk) continue;
		if (strcmp (info.category, kVstAudioEffectClass) != 0) continue;
		ClassEntry e;
		e.name = widen (info.name);
		memcpy (e.cid, info.cid, sizeof (TUID));
		PClassInfo2 i2;
		if (f2 && f2->getClassInfo2 (i, &i2) == kResultOk)
		{
			e.subCategories = widen (i2.subCategories);
			e.vendor = widen (i2.vendor);
			e.version = widen (i2.version);
		}
		list.push_back (e);
	}
	if (f2) f2->release ();
	return list;
}

bool RenderPlugin::create (const std::wstring& query, std::wstring& err)
{
	close ();
	auto list = classes ();
	if (list.empty ())
	{
		err = L"オーディオエフェクトのクラスがありません";
		return false;
	}
	const ClassEntry* pick = nullptr;
	if (query.empty ())
		pick = &list[0];
	else
	{
		std::wstring q = lower (query);
		for (auto& e : list)
			if (lower (e.name) == q) pick = &e;
		if (!pick)
		{
			std::vector<const ClassEntry*> hits;
			for (auto& e : list)
				if (lower (e.name).find (q) != std::wstring::npos) hits.push_back (&e);
			if (hits.size () == 1)
				pick = hits[0];
			else
			{
				err = hits.empty () ? L"クラス「" + query + L"」が見つかりません" : L"クラス「" + query + L"」に当てはまるものが複数あります:";
				for (auto* h : hits) err += L"\n  " + h->name;
				return false;
			}
		}
	}

	void* obj = nullptr;
	if (factory_->createInstance (pick->cid, IComponent::iid, &obj) != kResultOk || !obj)
	{
		err = L"インスタンスを作れません: " + pick->name;
		return false;
	}
	component_ = static_cast<IComponent*> (obj);
	className_ = pick->name;
	if (component_->initialize (hostApp_) != kResultOk)
	{
		err = L"IComponent::initialize に失敗しました(ライセンスが無い場合もここで失敗します)";
		component_->release ();
		component_ = nullptr;
		return false;
	}

	obj = nullptr;
	if (component_->queryInterface (IEditController::iid, &obj) == kResultOk && obj)
	{
		controller_ = static_cast<IEditController*> (obj);
		singleComponent_ = true;
	}
	else
	{
		TUID cid;
		if (component_->getControllerClassId (cid) == kResultOk &&
		    factory_->createInstance (cid, IEditController::iid, &obj) == kResultOk && obj)
		{
			controller_ = static_cast<IEditController*> (obj);
			if (controller_->initialize (hostApp_) != kResultOk) releaseAndNull (controller_);
		}
	}

	obj = nullptr;
	if (component_->queryInterface (IAudioProcessor::iid, &obj) == kResultOk && obj)
		processor_ = static_cast<IAudioProcessor*> (obj);
	if (!processor_)
	{
		err = L"IAudioProcessor がありません";
		close ();
		return false;
	}

	if (controller_)
	{
		if (!singleComponent_)
		{
			obj = nullptr;
			if (component_->queryInterface (IConnectionPoint::iid, &obj) == kResultOk) compCP_ = static_cast<IConnectionPoint*> (obj);
			obj = nullptr;
			if (controller_->queryInterface (IConnectionPoint::iid, &obj) == kResultOk) ctrlCP_ = static_cast<IConnectionPoint*> (obj);
			if (compCP_ && ctrlCP_)
			{
				ctrlCP_->connect (compCP_);
				compCP_->connect (ctrlCP_);
			}
		}
		controller_->setComponentHandler (&frame_);
		MemoryStream* s = new MemoryStream;
		if (component_->getState (s) == kResultOk)
		{
			s->rewind ();
			controller_->setComponentState (s);
		}
		s->release ();
	}
	return true;
}

void RenderPlugin::close ()
{
	stop ();
	if (compCP_ && ctrlCP_)
	{
		compCP_->disconnect (ctrlCP_);
		ctrlCP_->disconnect (compCP_);
	}
	releaseAndNull (compCP_);
	releaseAndNull (ctrlCP_);
	if (controller_)
	{
		controller_->setComponentHandler (nullptr);
		if (!singleComponent_) controller_->terminate ();
		releaseAndNull (controller_);
	}
	releaseAndNull (processor_);
	if (component_)
	{
		component_->terminate ();
		releaseAndNull (component_);
	}
	singleComponent_ = false;
	className_.clear ();
}

std::vector<BusDesc> RenderPlugin::inputBuses () const
{
	std::vector<BusDesc> v;
	if (!component_) return v;
	for (int32 i = 0; i < component_->getBusCount (kAudio, kInput); ++i)
	{
		BusInfo bi;
		if (component_->getBusInfo (kAudio, kInput, i, bi) != kResultOk) continue;
		v.push_back ({fromTChar (bi.name), bi.channelCount, bi.busType == kAux});
	}
	return v;
}

std::vector<BusDesc> RenderPlugin::outputBuses () const
{
	std::vector<BusDesc> v;
	if (!component_) return v;
	for (int32 i = 0; i < component_->getBusCount (kAudio, kOutput); ++i)
	{
		BusInfo bi;
		if (component_->getBusInfo (kAudio, kOutput, i, bi) != kResultOk) continue;
		v.push_back ({fromTChar (bi.name), bi.channelCount, bi.busType == kAux});
	}
	return v;
}

bool RenderPlugin::configure (int32 wantChannels, bool useSidechain, std::wstring& err)
{
	if (!processor_) return false;
	const int32 nIn = component_->getBusCount (kAudio, kInput);
	const int32 nOut = component_->getBusCount (kAudio, kOutput);
	if (nIn < 1 || nOut < 1)
	{
		err = L"音声の入力か出力のバスがありません";
		return false;
	}
	mainIn_ = 0;
	scIn_ = -1;
	mainOut_ = 0;
	bool foundMain = false;
	for (int32 i = 0; i < nIn; ++i)
	{
		BusInfo bi;
		if (component_->getBusInfo (kAudio, kInput, i, bi) != kResultOk) continue;
		if (bi.busType == kMain && !foundMain) { mainIn_ = i; foundMain = true; }
		else if (bi.busType == kAux && scIn_ < 0) scIn_ = i;
	}
	if (useSidechain && scIn_ < 0)
	{
		err = L"このプラグインにはサイドチェーン(Aux 入力)がありません";
		return false;
	}

	// 現在の(既定の)配置を土台に、メイン・サイドチェーン・出力だけ差し替えて試す
	std::vector<SpeakerArrangement> baseIn (nIn), baseOut (nOut);
	for (int32 i = 0; i < nIn; ++i)
		if (processor_->getBusArrangement (kInput, i, baseIn[i]) != kResultOk) baseIn[i] = SpeakerArr::kStereo;
	for (int32 i = 0; i < nOut; ++i)
		if (processor_->getBusArrangement (kOutput, i, baseOut[i]) != kResultOk) baseOut[i] = SpeakerArr::kStereo;

	const SpeakerArrangement mono = SpeakerArr::kMono, stereo = SpeakerArr::kStereo;
	SpeakerArrangement first = wantChannels >= 2 ? stereo : mono, second = wantChannels >= 2 ? mono : stereo;
	SpeakerArrangement candMain[2] = {first, second};
	bool ok = false;
	for (auto m : candMain)
	{
		SpeakerArrangement candOut[2] = {m, m == mono ? stereo : mono};
		for (auto o : candOut)
		{
			SpeakerArrangement candSc[3] = {m, m == mono ? stereo : mono, scIn_ >= 0 ? baseIn[scIn_] : m};
			for (auto s : candSc)
			{
				auto in = baseIn;
				auto out = baseOut;
				in[mainIn_] = m;
				if (scIn_ >= 0) in[scIn_] = s;
				out[mainOut_] = o;
				if (processor_->setBusArrangements (in.data (), nIn, out.data (), nOut) == kResultTrue)
				{
					ok = true;
					break;
				}
			}
			if (ok) break;
		}
		if (ok) break;
	}
	// どれも受け付けないときは、プラグインの既定の配置のまま使う
	inCh_.assign (nIn, 0);
	outCh_.assign (nOut, 0);
	for (int32 i = 0; i < nIn; ++i)
	{
		SpeakerArrangement a = 0;
		processor_->getBusArrangement (kInput, i, a);
		inCh_[i] = SpeakerArr::getChannelCount (a);
	}
	for (int32 i = 0; i < nOut; ++i)
	{
		SpeakerArrangement a = 0;
		processor_->getBusArrangement (kOutput, i, a);
		outCh_[i] = SpeakerArr::getChannelCount (a);
	}
	if (inCh_[mainIn_] < 1 || outCh_[mainOut_] < 1)
	{
		err = L"入出力のチャンネル構成を決められません";
		return false;
	}

	for (int32 i = 0; i < nIn; ++i) component_->activateBus (kAudio, kInput, i, i == mainIn_ || (useSidechain && i == scIn_));
	for (int32 i = 0; i < nOut; ++i) component_->activateBus (kAudio, kOutput, i, i == mainOut_);
	scActive_ = useSidechain;
	return true;
}

bool RenderPlugin::start (double sampleRate, int32 maxBlock, ProcessModes mode, std::wstring& err)
{
	if (!processor_ || started_) return started_;
	mode_ = mode;
	maxBlock_ = maxBlock;
	ProcessSetup setup {mode, kSample32, maxBlock, sampleRate};
	if (processor_->setupProcessing (setup) != kResultOk)
	{
		err = L"setupProcessing が失敗しました";
		return false;
	}
	if (component_->setActive (true) != kResultOk)
	{
		err = L"setActive が失敗しました";
		return false;
	}
	processor_->setProcessing (true);

	// バッファの器(使わないバスには無音を渡す)
	const size_t nIn = inCh_.size (), nOut = outCh_.size ();
	int32 totalCh = 0;
	for (auto c : inCh_) totalCh += c;
	for (auto c : outCh_) totalCh += c;
	scratch_.assign (totalCh, std::vector<float> (maxBlock, 0.f));
	inPtrs_.assign (nIn, {});
	outPtrs_.assign (nOut, {});
	inBufs_.assign (nIn, AudioBusBuffers {});
	outBufs_.assign (nOut, AudioBusBuffers {});
	int32 k = 0;
	for (size_t b = 0; b < nIn; ++b)
		for (int32 c = 0; c < inCh_[b]; ++c) inPtrs_[b].push_back (scratch_[k++].data ());
	for (size_t b = 0; b < nOut; ++b)
		for (int32 c = 0; c < outCh_[b]; ++c) outPtrs_[b].push_back (scratch_[k++].data ());

	memset (&context_, 0, sizeof (context_));
	context_.sampleRate = sampleRate;
	context_.tempo = 120.0;
	context_.timeSigNumerator = 4;
	context_.timeSigDenominator = 4;
	context_.state = ProcessContext::kTempoValid | ProcessContext::kTimeSigValid | ProcessContext::kPlaying;
	started_ = true;
	return true;
}

void RenderPlugin::stop ()
{
	if (!started_) return;
	processor_->setProcessing (false);
	component_->setActive (false);
	started_ = false;
}

void RenderPlugin::process (float* const* mainIn, float* const* sc, float* const* out, int32 numSamples,
                            ParamChanges& inChanges, ParamChanges& outChanges)
{
	const size_t nIn = inCh_.size (), nOut = outCh_.size ();
	for (size_t b = 0; b < nIn; ++b)
	{
		auto& bb = inBufs_[b];
		bb.numChannels = inCh_[b];
		bb.silenceFlags = 0;
		if (static_cast<int32> (b) == mainIn_)
			bb.channelBuffers32 = const_cast<float**> (mainIn);
		else if (static_cast<int32> (b) == scIn_ && scActive_ && sc)
			bb.channelBuffers32 = const_cast<float**> (sc);
		else
		{
			for (auto* p : inPtrs_[b]) memset (p, 0, sizeof (float) * numSamples);
			bb.channelBuffers32 = inPtrs_[b].data ();
			bb.silenceFlags = (inCh_[b] >= 64) ? ~0ull : ((1ull << inCh_[b]) - 1);
		}
	}
	for (size_t b = 0; b < nOut; ++b)
	{
		auto& bb = outBufs_[b];
		bb.numChannels = outCh_[b];
		bb.silenceFlags = 0;
		bb.channelBuffers32 = static_cast<int32> (b) == mainOut_ ? const_cast<float**> (out) : outPtrs_[b].data ();
	}

	ProcessData data;
	data.processMode = mode_;
	data.symbolicSampleSize = kSample32;
	data.numSamples = numSamples;
	data.numInputs = static_cast<int32> (nIn);
	data.numOutputs = static_cast<int32> (nOut);
	data.inputs = inBufs_.data ();
	data.outputs = outBufs_.data ();
	data.inputParameterChanges = &inChanges;
	data.outputParameterChanges = &outChanges;
	data.processContext = &context_;

	processor_->process (data);
	context_.projectTimeSamples += numSamples;
	context_.continousTimeSamples += numSamples;
	context_.systemTime = 0;
}

int32 RenderPlugin::latency () const
{
	return processor_ ? static_cast<int32> (processor_->getLatencySamples ()) : 0;
}

uint32 RenderPlugin::tailSamples () const
{
	return processor_ ? processor_->getTailSamples () : 0;
}

// MadoiHost と同じ形式: "MHS1" + uint32 長さ + プロセッサ状態 + uint32 長さ + コントローラ状態
std::vector<char> RenderPlugin::saveState ()
{
	std::vector<char> out;
	if (!component_) return out;
	auto put = [&out] (const std::vector<char>& v) {
		uint32 n = static_cast<uint32> (v.size ());
		out.insert (out.end (), reinterpret_cast<char*> (&n), reinterpret_cast<char*> (&n) + 4);
		out.insert (out.end (), v.begin (), v.end ());
	};
	out = {'M', 'H', 'S', '1'};
	MemoryStream* s = new MemoryStream;
	component_->getState (s);
	put (s->data ());
	s->release ();
	s = new MemoryStream;
	if (controller_) controller_->getState (s);
	put (s->data ());
	s->release ();
	return out;
}

bool RenderPlugin::loadState (const std::vector<char>& data)
{
	if (!component_ || data.size () < 12 || memcmp (data.data (), "MHS1", 4) != 0) return false;
	size_t pos = 4;
	auto get = [&] (std::vector<char>& v) {
		if (pos + 4 > data.size ()) return false;
		uint32 n;
		memcpy (&n, data.data () + pos, 4);
		pos += 4;
		if (pos + n > data.size ()) return false;
		v.assign (data.begin () + pos, data.begin () + pos + n);
		pos += n;
		return true;
	};
	std::vector<char> comp, ctrl;
	if (!get (comp) || !get (ctrl)) return false;
	MemoryStream* s = new MemoryStream (comp);
	bool ok = component_->setState (s) == kResultOk;
	if (controller_)
	{
		s->rewind ();
		controller_->setComponentState (s);
		if (!ctrl.empty ())
		{
			MemoryStream* c = new MemoryStream (ctrl);
			controller_->setState (c);
			c->release ();
		}
	}
	s->release ();
	return ok;
}

} // namespace MadoiRender
