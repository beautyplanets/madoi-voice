// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "processor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <xmmintrin.h>

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Madoi;

namespace Harmony {

namespace {
// 無音近くの非正規化数で重くならないように(FTZ / DAZ)
struct ScopedFlushDenormals
{
	unsigned int old;
	ScopedFlushDenormals () : old (_mm_getcsr ()) { _mm_setcsr (old | 0x8040); }
	~ScopedFlushDenormals () { _mm_setcsr (old); }
};
} // namespace

Processor::Processor ()
{
	setControllerClass (kControllerUID);
	for (auto& n : norm_)
		n.store (0.0);
	norm_[kParamOutputGain].store (gainDbToNormalized (0.0));
	for (ParamID id = kFirstSavedParam; id < static_cast<ParamID> (kNumParams); ++id)
		norm_[id].store (specOf (id).defNormalized ());
}

tresult PLUGIN_API Processor::setupProcessing (ProcessSetup& setup)
{
	if (setup.sampleRate > 0)
	{
		sampleRate_ = setup.sampleRate;
		dsp_.setParams (makeParams ()); // 遅延(Window)を先に決めておく
		dsp_.prepare (setup.sampleRate, 2);
	}
	return ProcessorBase::setupProcessing (setup);
}

tresult PLUGIN_API Processor::setActive (TBool state)
{
	if (state)
		dsp_.reset ();
	return ProcessorBase::setActive (state);
}

void Processor::readParameterChanges (IParameterChanges* changes)
{
	if (!changes)
		return;
	const int32 count = changes->getParameterCount ();
	for (int32 i = 0; i < count; ++i)
	{
		IParamValueQueue* queue = changes->getParameterData (i);
		if (!queue)
			continue;
		const int32 points = queue->getPointCount ();
		int32 offset = 0;
		ParamValue value = 0.0;
		if (points <= 0 || queue->getPoint (points - 1, offset, value) != kResultTrue)
			continue;
		const ParamID id = queue->getParameterId ();
		if (id < static_cast<ParamID> (kNumParams))
			norm_[id].store (value);
		if (id == kParamOutputGain)
			setOutputGainDb (normalizedToGainDb (value));
	}
}

Params Processor::makeParams ()
{
	auto v = [this] (ParamID id) { return specOf (id).toPlain (norm_[id].load ()); };
	Params p;
	p.bypass = norm_[kParamBypass].load () >= 0.5;
	// キー: 手動ならボタンの値。AutoAdapt なら AutoAdapt の判定(未判定ならハモりを出さない)
	if (norm_[kParamKeySource].load () >= 0.5)
	{
		p.keyValid = keyState_.valid;
		p.key = keyState_.tonic;
		p.scale = keyState_.mode == 1 ? kScaleMinor : kScaleMajor;
	}
	else
	{
		p.keyValid = true;
		p.key = roundIndex (v (kParamKey), 12);
		p.scale = roundIndex (v (kParamScale), kNumScales);
	}
	const ParamID vid[kVoices][3] = {{kParamVoice1, kParamLevel1, kParamPan1}, {kParamVoice2, kParamLevel2, kParamPan2}};
	for (int k = 0; k < kVoices; ++k)
	{
		p.voice[k].interval = roundIndex (v (vid[k][0]), kNumIntervals);
		p.voice[k].levelDb = v (vid[k][1]);
		p.voice[k].pan = v (vid[k][2]) * 0.01;
	}
	p.dryDb = v (kParamDry);
	p.formant = v (kParamFormant) * 0.01;
	p.humanize = v (kParamHumanize) * 0.01;
	p.sensitivity = v (kParamSensitivity);
	p.windowMs = std::floor (v (kParamWindow) + 0.5); // 1ms 単位(遅延の通知が細かくなりすぎないように)
	return p;
}

template <typename T>
void Processor::processBlock (T** in, T** out, int32 numIn, int32 numOut, int32 numSamples, uint64 inSilence)
{
	ScopedFlushDenormals ftz;
	pushInput (in, numIn, numSamples, inSilence);

#ifdef _WIN32
	keyState_ = autoAdapt_.read ();
#endif
	const Params p = makeParams ();
	dsp_.setParams (p);

	const int32 n = numIn < numOut ? numIn : numOut;
	Meter m;
	dsp_.process (in, out, n, numSamples, m);
	for (int32 c = n; c < numOut; ++c)
		std::memcpy (out[c], out[0], sizeof (T) * static_cast<size_t> (numSamples));
	if (SharedState* s = shared ())
	{
		s->extra[kExtraIn].update (m.inNote);
		s->extra[kExtraVoice1].update (m.voiceNote[0]);
		s->extra[kExtraVoice2].update (m.voiceNote[1]);
		const bool fromAuto = norm_[kParamKeySource].load () >= 0.5;
		s->extra[kExtraKey].update (encodeKey (p.keyValid, p.key, p.scale, fromAuto,
		                                       fromAuto && !p.keyValid && keyState_.reason == Madoi::kAutoAdaptReasonUnable));
	}
	finishOutput (out, numOut, numSamples);
}

tresult PLUGIN_API Processor::process (ProcessData& data)
{
	readParameterChanges (data.inputParameterChanges);
	if (data.numSamples <= 0 || data.numInputs == 0 || data.numOutputs == 0)
		return kResultOk;
	AudioBusBuffers& inBus = data.inputs[0];
	AudioBusBuffers& outBus = data.outputs[0];
	if (inBus.numChannels <= 0 || outBus.numChannels <= 0)
		return kResultOk;
	// 遅延線の中身を最後まで出すため、無音でも処理する
	if (data.symbolicSampleSize == kSample32)
		processBlock<Sample32> (inBus.channelBuffers32, outBus.channelBuffers32, inBus.numChannels, outBus.numChannels,
		                        data.numSamples, 0);
	else
		processBlock<Sample64> (inBus.channelBuffers64, outBus.channelBuffers64, inBus.numChannels, outBus.numChannels,
		                        data.numSamples, 0);
	outBus.silenceFlags = 0;
	return kResultOk;
}

uint32 PLUGIN_API Processor::getLatencySamples ()
{
	// パラメータから求める(Window を変えた直後、処理が切り替わる前にホストが聞いてきても新しい値を返す)
	const double ms = std::floor (specOf (kParamWindow).toPlain (norm_[kParamWindow].load ()) + 0.5);
	return static_cast<uint32> (windowToLatency (ms, sampleRate_));
}

tresult PLUGIN_API Processor::setState (IBStream* state)
{
	if (!state)
		return kResultFalse;
	IBStreamer s (state, kLittleEndian);
	int32 version = 0;
	if (!s.readInt32 (version) || version < 1)
		return kResultFalse;
	int8 bypass = 0;
	double gain = 0.0;
	if (s.readInt8 (bypass))
		norm_[kParamBypass].store (bypass ? 1.0 : 0.0);
	if (s.readDouble (gain) && std::isfinite (gain))
	{
		norm_[kParamOutputGain].store (gainDbToNormalized (gain));
		setOutputGainDb (normalizedToGainDb (gainDbToNormalized (gain)));
	}
	// 版 1: ID 13 まで。Window は版 1 の遅延(22ms)、Key Source は手動
	if (version < 2)
	{
		norm_[kParamWindow].store (kSpecWindow.toNormalized (kWindowV1Ms));
		norm_[kParamKeySource].store (0.0);
	}
	const ParamID end = static_cast<ParamID> (version >= 2 ? kNumParams : kNumParamsV1);
	for (ParamID id = kFirstSavedParam; id < end; ++id)
	{
		double v;
		if (s.readDouble (v) && std::isfinite (v))
			norm_[id].store (specOf (id).toNormalized (v));
	}
	readUiTail (s);
	return kResultOk;
}

tresult PLUGIN_API Processor::getState (IBStream* state)
{
	if (!state)
		return kResultFalse;
	IBStreamer s (state, kLittleEndian);
	s.writeInt32 (kStateVersion);
	s.writeInt8 (norm_[kParamBypass].load () >= 0.5 ? 1 : 0);
	s.writeDouble (normalizedToGainDb (norm_[kParamOutputGain].load ()));
	for (ParamID id = kFirstSavedParam; id < static_cast<ParamID> (kNumParams); ++id)
		s.writeDouble (specOf (id).toPlain (norm_[id].load ()));
	writeUiTail (s); // 画面側の状態(プリセット名)を末尾に
	return kResultOk;
}

} // namespace Harmony
