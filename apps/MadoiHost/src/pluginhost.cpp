// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "pluginhost.h"
#include "hostlang.h"

#include <cstring>
#include <filesystem>

namespace MadoiHost {

namespace fs = std::filesystem;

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

std::wstring widen (const char* s)
{
	int n = MultiByteToWideChar (CP_UTF8, 0, s, -1, nullptr, 0);
	std::wstring w (n > 0 ? n - 1 : 0, L'\0');
	if (n > 1) MultiByteToWideChar (CP_UTF8, 0, s, -1, w.data (), n);
	return w;
}
} // namespace

PluginInstance::PluginInstance () : hostApp_ (new HostApplication)
{
	frame_.transfer = &transfer_;
}

PluginInstance::~PluginInstance ()
{
	unload ();
	hostApp_->release ();
}

bool PluginInstance::load (const std::wstring& pathIn, std::wstring& err)
{
	unload ();
	fs::path p (pathIn);
	std::error_code ec;
	if (fs::is_directory (p, ec))
		p = p / L"Contents" / L"x86_64-win" / p.filename ();
	if (!fs::is_regular_file (p, ec))
	{
		err = tr (L"プラグインのファイルが見つかりません:\n", L"Plug-in file not found:\n") + p.wstring ();
		return false;
	}

	module_ = LoadLibraryW (p.c_str ());
	if (!module_)
	{
		err = tr (L"DLL を読み込めません (エラー ", L"Cannot load the DLL (error ") + std::to_wstring (GetLastError ()) + L"):\n" + p.wstring ();
		return false;
	}
	if (auto init = reinterpret_cast<InitFunc> (GetProcAddress (module_, "InitDll")))
	{
		if (!init ())
		{
			err = tr (L"InitDll が失敗しました", L"InitDll failed");
			unload ();
			return false;
		}
	}
	auto getFactory = reinterpret_cast<FactoryFunc> (GetProcAddress (module_, "GetPluginFactory"));
	factory_ = getFactory ? getFactory () : nullptr;
	if (!factory_)
	{
		err = tr (L"VST3 プラグインではありません(GetPluginFactory がない)", L"This is not a VST3 plug-in (GetPluginFactory is missing)");
		unload ();
		return false;
	}

	// 最初のオーディオエフェクトのクラスを使う
	for (int32 i = 0; i < factory_->countClasses (); ++i)
	{
		PClassInfo info;
		if (factory_->getClassInfo (i, &info) != kResultOk) continue;
		if (strcmp (info.category, kVstAudioEffectClass) != 0) continue;
		void* obj = nullptr;
		if (factory_->createInstance (info.cid, IComponent::iid, &obj) == kResultOk && obj)
		{
			component_ = static_cast<IComponent*> (obj);
			name_ = widen (info.name);
			break;
		}
	}
	if (!component_)
	{
		err = tr (L"オーディオエフェクトのクラスが見つかりません", L"No audio effect class was found");
		unload ();
		return false;
	}
	if (component_->initialize (hostApp_) != kResultOk)
	{
		err = tr (L"プラグインの初期化(IComponent::initialize)に失敗しました", L"Failed to initialize the plug-in (IComponent::initialize)");
		component_->release ();
		component_ = nullptr;
		unload ();
		return false;
	}

	// コントローラ: 同じオブジェクトが実装していればそれ、なければ別クラスを作る
	void* obj = nullptr;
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
			if (controller_->initialize (hostApp_) != kResultOk)
			{
				controller_->release ();
				controller_ = nullptr;
			}
		}
	}

	obj = nullptr;
	if (component_->queryInterface (IAudioProcessor::iid, &obj) == kResultOk && obj)
		processor_ = static_cast<IAudioProcessor*> (obj);
	if (!processor_)
	{
		err = tr (L"IAudioProcessor がありません", L"IAudioProcessor is missing");
		unload ();
		return false;
	}

	if (controller_)
	{
		// 両方向をつなぐ(プロセッサ側は接続時にコントローラへメッセージを送ってくる)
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

		// プロセッサの初期状態をコントローラに伝える
		MemoryStream* s = new MemoryStream;
		if (component_->getState (s) == kResultOk)
		{
			s->rewind ();
			controller_->setComponentState (s);
		}
		s->release ();
	}

	path_ = pathIn;
	return true;
}

void PluginInstance::unload ()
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
	releaseAndNull (factory_);
	if (module_)
	{
		if (auto exitDll = reinterpret_cast<InitFunc> (GetProcAddress (module_, "ExitDll"))) exitDll ();
		FreeLibrary (module_);
		module_ = nullptr;
	}
	singleComponent_ = false;
	name_.clear ();
	path_.clear ();
}

bool PluginInstance::start (double sampleRate, int32 maxBlock, std::wstring& err)
{
	if (!processor_ || started_) return started_;
	sampleRate_ = sampleRate;

	SpeakerArrangement in = SpeakerArr::kStereo, out = SpeakerArr::kStereo;
	if (processor_->setBusArrangements (&in, 1, &out, 1) != kResultTrue)
	{
		err = tr (L"ステレオの入出力に対応していません", L"The plug-in does not support stereo input and output");
		return false;
	}
	component_->activateBus (kAudio, kInput, 0, true);
	component_->activateBus (kAudio, kOutput, 0, true);

	ProcessSetup setup {kRealtime, kSample32, maxBlock, sampleRate};
	if (processor_->setupProcessing (setup) != kResultOk)
	{
		err = tr (L"setupProcessing が失敗しました", L"setupProcessing failed");
		return false;
	}
	if (component_->setActive (true) != kResultOk)
	{
		err = tr (L"setActive が失敗しました", L"setActive failed");
		return false;
	}
	processor_->setProcessing (true);

	memset (&context_, 0, sizeof (context_));
	context_.sampleRate = sampleRate;
	context_.tempo = 120.0;
	context_.timeSigNumerator = 4;
	context_.timeSigDenominator = 4;
	context_.state = ProcessContext::kTempoValid | ProcessContext::kTimeSigValid | ProcessContext::kPlaying;
	transfer_.clear ();
	started_ = true;
	return true;
}

void PluginInstance::stop ()
{
	if (!started_) return;
	processor_->setProcessing (false);
	component_->setActive (false);
	started_ = false;
}

void PluginInstance::process (float* const* in, float* const* out, int32 numSamples)
{
	AudioBusBuffers inBus, outBus;
	inBus.numChannels = 2;
	inBus.channelBuffers32 = const_cast<float**> (in);
	outBus.numChannels = 2;
	outBus.channelBuffers32 = const_cast<float**> (out);

	inChanges_.clear ();
	outChanges_.clear ();
	transfer_.drainTo (inChanges_);

	ProcessData data;
	data.processMode = kRealtime;
	data.symbolicSampleSize = kSample32;
	data.numSamples = numSamples;
	data.numInputs = 1;
	data.numOutputs = 1;
	data.inputs = &inBus;
	data.outputs = &outBus;
	data.inputParameterChanges = &inChanges_;
	data.outputParameterChanges = &outChanges_;
	data.processContext = &context_;

	processor_->process (data);
	context_.projectTimeSamples += numSamples;
	context_.continousTimeSamples += numSamples;
}

int32 PluginInstance::latency () const
{
	return processor_ ? static_cast<int32> (processor_->getLatencySamples ()) : 0;
}

// 形式: "MHS1" + uint32 長さ + プロセッサ状態 + uint32 長さ + コントローラ状態
std::vector<char> PluginInstance::saveState ()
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

bool PluginInstance::loadState (const std::vector<char>& data)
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

} // namespace MadoiHost
