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

namespace Delay {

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
		dsp_.prepare (setup.sampleRate);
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

template <typename T>
void Processor::processBlock (T** in, T** out, int32 numIn, int32 numOut, int32 numSamples, uint64 inSilence)
{
	ScopedFlushDenormals ftz;
	pushInput (in, numIn, numSamples, inSilence);

	auto v = [this] (ParamID id) { return specOf (id).toPlain (norm_[id].load ()); };
	Params p;
	p.bypass = norm_[kParamBypass].load () >= 0.5;
	p.delayMs = delayMsOf (v (kParamTime), roundIndex (v (kParamNote), kNumNotes), v (kParamBpm));
	p.feedback = v (kParamFeedback) / 100.0;
	p.mixDb = v (kParamMix);
	p.pingPong = norm_[kParamPingPong].load () >= 0.5;
	p.width = v (kParamWidth) / 100.0;
	p.lowCut = v (kParamLowCut);
	p.highCut = v (kParamHighCut);
	p.duckAmount = v (kParamDuckAmount);
	p.duckSens = v (kParamDuckSens);
	p.duckRelease = v (kParamDuckRelease);
	p.wobble = v (kParamWobble) / 100.0;
	dsp_.setParams (p);

	const int32 n = numIn < numOut ? numIn : numOut;
	Meter m;
	dsp_.process (in, out, n, numSamples, m);
	for (int32 c = n; c < numOut; ++c)
		std::memcpy (out[c], out[0], sizeof (T) * static_cast<size_t> (numSamples));
	if (SharedState* s = shared ())
	{
		s->extra[kExtraDuck].update (m.duckDb);
		s->extra[kExtraSinging].update (m.singing ? 1.0f : 0.0f);
		s->extra[kExtraWet].update (std::max (0.0f, m.wetDb + kOffset));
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
	// エコーの残りを最後まで出すため、無音でも処理する
	if (data.symbolicSampleSize == kSample32)
		processBlock<Sample32> (inBus.channelBuffers32, outBus.channelBuffers32, inBus.numChannels, outBus.numChannels,
		                        data.numSamples, 0);
	else
		processBlock<Sample64> (inBus.channelBuffers64, outBus.channelBuffers64, inBus.numChannels, outBus.numChannels,
		                        data.numSamples, 0);
	outBus.silenceFlags = 0;
	return kResultOk;
}

uint32 PLUGIN_API Processor::getTailSamples ()
{
	// エコーが -60dB まで小さくなるまで(最大 30 秒)
	auto v = [this] (ParamID id) { return specOf (id).toPlain (norm_[id].load ()); };
	const double ms = delayMsOf (v (kParamTime), roundIndex (v (kParamNote), kNumNotes), v (kParamBpm));
	const double fb = std::clamp (v (kParamFeedback) / 100.0, 0.0, 0.95);
	const double repeats = fb > 0.001 ? 60.0 / (-20.0 * std::log10 (fb)) + 1.0 : 1.0;
	const double sec = std::min (30.0, ms * 0.001 * repeats + 0.05);
	return static_cast<uint32> (sec * sampleRate ());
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
	// 版 1: ID 12 まで、ID 11 は dB。ダッキングの敏感さ・戻りは初期値のまま
	const ParamID end = static_cast<ParamID> (version >= 2 ? kNumParams : kNumParamsV1);
	for (ParamID id = kFirstSavedParam; id < end; ++id)
	{
		double v;
		if (s.readDouble (v) && std::isfinite (v))
		{
			if (version < 2 && id == kParamDuckAmount)
				v = duckDbToAmount (v);
			norm_[id].store (specOf (id).toNormalized (v));
		}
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

} // namespace Delay
