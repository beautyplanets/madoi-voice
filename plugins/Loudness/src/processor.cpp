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

namespace Loudness {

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
		meter_.prepare (setup.sampleRate);
	return ProcessorBase::setupProcessing (setup);
}

tresult PLUGIN_API Processor::setActive (TBool state)
{
	(void)state; // 再生の止め / 始めでは統合値を消さない(リセットボタンでだけ消す)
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

	// 音はそのまま(出力ゲインだけ)。測るのは出力ゲインをかけた後
	for (int32 c = 0; c < numOut; ++c)
	{
		const T* src = in[c < numIn ? c : 0];
		if (out[c] != src)
			std::memcpy (out[c], src, sizeof (T) * static_cast<size_t> (numSamples));
	}
	finishOutput (out, numOut, numSamples);

	const double r = norm_[kParamReset].load ();
	if (r != lastReset_)
	{
		lastReset_ = r;
		meter_.reset ();
	}
	meter_.process (out, numOut, numSamples);
	if (SharedState* s = shared ())
	{
		auto off = [] (double v) { return static_cast<float> (std::max (0.0, v + kOffset)); };
		s->extra[kExtraMomentary].update (off (meter_.momentary ()));
		s->extra[kExtraShortTerm].update (off (meter_.shortTerm ()));
		s->extra[kExtraIntegrated].update (off (meter_.integrated ()));
		s->extra[kExtraLra].update (static_cast<float> (meter_.lra ()) + 0.0001f);
		s->extra[kExtraTruePeakMax].update (off (meter_.truePeakMax ()));
		s->extra[kExtraTruePeak].update (off (meter_.takeBlockTruePeak ()));
		s->extra[kExtraSeconds].update (static_cast<float> (meter_.seconds ()) + 0.0001f);
	}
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
	// 無音も「無音」として測る
	if (data.symbolicSampleSize == kSample32)
		processBlock<Sample32> (inBus.channelBuffers32, outBus.channelBuffers32, inBus.numChannels,
		                        outBus.numChannels, data.numSamples, 0);
	else
		processBlock<Sample64> (inBus.channelBuffers64, outBus.channelBuffers64, inBus.numChannels,
		                        outBus.numChannels, data.numSamples, 0);
	outBus.silenceFlags = 0;
	return kResultOk;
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
	for (ParamID id = kFirstSavedParam; id < static_cast<ParamID> (kNumParams); ++id)
	{
		double v;
		if (s.readDouble (v) && std::isfinite (v))
			norm_[id].store (specOf (id).toNormalized (v));
	}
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
	return kResultOk;
}

} // namespace Loudness
