// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "controllerbase.h"

#include "processorbase.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstmessage.h"

#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace Madoi {

//------------------------------------------------------------------------------
// 画面側の状態(プリセット名)
//  形式(リトルエンディアン): 'MDUI' 版 個数 { 種類 文字数 UTF-16 の文字... [版 2: 変更あり(int8) 値の個数 値(double)...] }
//  ホストが保存する Controller の状態と、Processor の状態の末尾(ホストが Controller の状態を保存しない場合用)の
//  両方に同じものを入れる。知らない形式や壊れたデータは無視する(プリセット名が初期値のままになるだけ)
//------------------------------------------------------------------------------
namespace {
constexpr int32 kUiStateMagic = 0x4955444D; // "MDUI"
constexpr int32 kUiStateVersion = 2;
constexpr int32 kMaxLabels = 8;
constexpr int32 kMaxNameLength = 1024;
constexpr int32 kMaxSnapshot = 4096;
constexpr double kModifiedEps = 1e-6;

void put32 (std::string& out, int32 v)
{
	const uint32 u = static_cast<uint32> (v);
	for (int i = 0; i < 4; ++i)
		out.push_back (static_cast<char> ((u >> (8 * i)) & 0xFF));
}
void put16 (std::string& out, uint16 v)
{
	out.push_back (static_cast<char> (v & 0xFF));
	out.push_back (static_cast<char> (v >> 8));
}
void putDouble (std::string& out, double v)
{
	uint64 u = 0;
	std::memcpy (&u, &v, sizeof (u));
	for (int i = 0; i < 8; ++i)
		out.push_back (static_cast<char> ((u >> (8 * i)) & 0xFF));
}

struct Reader
{
	const std::string& b;
	size_t pos = 0;
	bool get (void* dst, size_t n)
	{
		if (pos + n > b.size ())
			return false;
		std::memcpy (dst, b.data () + pos, n); // リトルエンディアンの Windows 前提
		pos += n;
		return true;
	}
	bool i32 (int32& v) { return get (&v, 4); }
	bool u16 (uint16& v) { return get (&v, 2); }
	bool i8 (int8& v) { return get (&v, 1); }
	bool f64 (double& v) { return get (&v, 8); }
};
} // namespace

std::string ControllerBase::serializeUiState () const
{
	const std::vector<PresetLabel> labels = presetLabels ();
	std::string out;
	put32 (out, kUiStateMagic);
	put32 (out, kUiStateVersion);
	put32 (out, static_cast<int32> (std::min<size_t> (labels.size (), kMaxLabels)));
	for (size_t k = 0; k < labels.size () && k < static_cast<size_t> (kMaxLabels); ++k)
	{
		const PresetLabel& l = labels[k];
		put32 (out, l.kind);
		const int32 n = static_cast<int32> (std::min<size_t> (l.name.size (), kMaxNameLength));
		put32 (out, n);
		for (int32 i = 0; i < n; ++i)
			put16 (out, static_cast<uint16> (l.name[static_cast<size_t> (i)]));
		out.push_back (l.modified ? 1 : 0);
		const int32 m = static_cast<int32> (std::min<size_t> (l.snapshot.size (), kMaxSnapshot));
		put32 (out, m);
		for (int32 i = 0; i < m; ++i)
			putDouble (out, l.snapshot[static_cast<size_t> (i)]);
	}
	return out;
}

void ControllerBase::parseUiState (const std::string& bytes)
{
	Reader r {bytes};
	int32 magic = 0, version = 0, count = 0;
	if (!r.i32 (magic) || magic != kUiStateMagic || !r.i32 (version) || version < 1 || !r.i32 (count) ||
	    count < 0 || count > kMaxLabels)
		return;
	std::vector<PresetLabel> labels;
	for (int32 k = 0; k < count; ++k)
	{
		PresetLabel l;
		int32 n = 0;
		if (!r.i32 (l.kind) || !r.i32 (n) || n < 0 || n > kMaxNameLength)
			return;
		for (int32 i = 0; i < n; ++i)
		{
			uint16 ch = 0;
			if (!r.u16 (ch))
				return;
			l.name.push_back (static_cast<wchar_t> (ch));
		}
		if (version >= 2)
		{
			int8 mod = 0;
			int32 m = 0;
			if (!r.i8 (mod) || !r.i32 (m) || m < 0 || m > kMaxSnapshot)
				return;
			l.modified = mod != 0;
			for (int32 i = 0; i < m; ++i)
			{
				double v = 0.0;
				if (!r.f64 (v))
					return;
				l.snapshot.push_back (v);
			}
		}
		labels.push_back (l);
	}
	restorePresetLabels (labels);
	publishUiState ();
}

tresult PLUGIN_API ControllerBase::getState (IBStream* state)
{
	if (!state)
		return kResultFalse;
	const std::string bytes = serializeUiState ();
	int32 written = 0;
	state->write (const_cast<char*> (bytes.data ()), static_cast<int32> (bytes.size ()), &written);
	return kResultOk;
}

tresult PLUGIN_API ControllerBase::setState (IBStream* state)
{
	if (!state)
		return kResultFalse;
	std::string bytes;
	char buf[4096];
	for (;;)
	{
		int32 got = 0;
		if (state->read (buf, sizeof (buf), &got) != kResultOk || got <= 0)
			break;
		bytes.append (buf, static_cast<size_t> (got));
		if (bytes.size () > static_cast<size_t> (kUiTailMaxBytes))
			return kResultOk;
	}
	parseUiState (bytes);
	return kResultOk;
}

void ControllerBase::restoreUiStateFromComponent (IBStreamer& s)
{
	std::string bytes;
	if (readUiTailBytes (s, bytes))
		parseUiState (bytes);
	else
		publishUiState (); // 末尾が無い(古い状態): 今の名前と値を Processor に渡しておく
}

void ControllerBase::publishUiState ()
{
	if (shared_)
		shared_->setUiState (serializeUiState ());
}

//------------------------------------------------------------------------------
// プリセットをいじったかどうか
//------------------------------------------------------------------------------
void ControllerBase::setPresetParams (ParamID first, ParamID end, std::initializer_list<ParamID> exclude)
{
	presetParams_.clear ();
	for (ParamID id = first; id < end; ++id)
		if (std::find (exclude.begin (), exclude.end (), id) == exclude.end ())
			presetParams_.push_back (id);
	snapshot_.clear ();
	for (ParamID id : presetParams_)
		snapshot_.push_back (getParamNormalized (id));
}

void ControllerBase::presetChanged ()
{
	snapshot_.clear ();
	for (ParamID id : presetParams_)
		snapshot_.push_back (getParamNormalized (id));
	publishUiState ();
	markDirty ();
}

void ControllerBase::restorePresetSnapshot (const PresetLabel& l)
{
	if (l.snapshot.size () == presetParams_.size ())
	{
		snapshot_ = l.snapshot;
		return;
	}
	// 古い形式(値が無い): 読み込んだ値をそのままプリセットの値とみなす
	snapshot_.clear ();
	for (ParamID id : presetParams_)
		snapshot_.push_back (getParamNormalized (id));
}

bool ControllerBase::presetParamsModified () const
{
	auto* self = const_cast<ControllerBase*> (this);
	for (size_t i = 0; i < presetParams_.size () && i < snapshot_.size (); ++i)
		if (std::fabs (self->getParamNormalized (presetParams_[i]) - snapshot_[i]) > kModifiedEps)
			return true;
	return false;
}

tresult PLUGIN_API ControllerBase::terminate ()
{
	setShared (nullptr);
	return EditController::terminate ();
}

tresult PLUGIN_API ControllerBase::notify (IMessage* message)
{
	if (message && message->getMessageID () &&
	    std::strcmp (message->getMessageID (), kMsgShared) == 0)
	{
		IAttributeList* attrs = message->getAttributes ();
		int64 ptr = 0;
		int64 pid = 0;
		if (attrs && attrs->getInt (kAttrPtr, ptr) == kResultTrue &&
		    attrs->getInt (kAttrPid, pid) == kResultTrue &&
		    pid == static_cast<int64> (GetCurrentProcessId ()) && ptr != 0)
		{
			setShared (reinterpret_cast<SharedState*> (static_cast<intptr_t> (ptr)));
		}
		return kResultOk;
	}
	return EditController::notify (message);
}

void ControllerBase::setShared (SharedState* s)
{
	if (s == shared_)
		return;
	if (s)
		s->addRef ();
	if (shared_)
		shared_->release ();
	shared_ = s;
	publishUiState (); // Processor に今のプリセット名を渡す
}

void ControllerBase::addOutputGainParameter (ParamID id)
{
	gainParam_ = id;
	auto* gain = new RangeParameter (STR16 ("Output Gain"), id, STR16 ("dB"), kGainMinDb, kGainMaxDb,
	                                 0.0, 0, ParameterInfo::kCanAutomate);
	gain->setPrecision (1);
	parameters.addParameter (gain);
}

double ControllerBase::outputGainDb () const
{
	if (gainParam_ == 0xFFFFFFFF)
		return 0.0;
	return normalizedToGainDb (const_cast<ControllerBase*> (this)->getParamNormalized (gainParam_));
}

void ControllerBase::beginGainEdit ()
{
	if (gainParam_ != 0xFFFFFFFF)
		beginEdit (gainParam_);
}

void ControllerBase::setGainDb (double db)
{
	if (gainParam_ == 0xFFFFFFFF)
		return;
	const double v = gainDbToNormalized (db);
	setParamNormalized (gainParam_, v);
	performEdit (gainParam_, v);
}

void ControllerBase::endGainEdit ()
{
	if (gainParam_ != 0xFFFFFFFF)
		endEdit (gainParam_);
}

void ControllerBase::markDirty ()
{
	if (componentHandler)
	{
		FUnknownPtr<IComponentHandler2> handler2 (componentHandler);
		if (handler2)
			handler2->setDirty (true);
	}
}

} // namespace Madoi
