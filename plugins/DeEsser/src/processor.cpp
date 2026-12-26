// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "processor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <algorithm>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Madoi;

namespace DeEsser {


Processor::Processor ()
{
	setControllerClass (kControllerUID);
	for (auto& n : norm_)
		n.store (0.0);
	norm_[kParamOutputGain].store (gainDbToNormalized (0.0));
	for (ParamID id : kDoubleParams)
		norm_[id].store (specOf (id).defNormalized ());
	norm_[kParamShape].store (indexToNormalized (kDefShape, kShapeCount));
	norm_[kParamMode].store (indexToNormalized (kDefMode, kModeCount));
	norm_[kParamDetect].store (indexToNormalized (kDefDetect, kDetectCount));
	norm_[kParamListen].store (indexToNormalized (kDefListen, kListenCount));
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
	pushInput (in, numIn, numSamples, inSilence);

	Params p;
	p.bypass = norm_[kParamBypass].load () >= 0.5;
	p.freq = kSpecFreq.toPlain (norm_[kParamFreq].load ());
	p.width = kSpecWidth.toPlain (norm_[kParamWidth].load ());
	p.threshold = kSpecThreshold.toPlain (norm_[kParamThreshold].load ());
	p.range = kSpecRange.toPlain (norm_[kParamRange].load ());
	p.releaseMs = kSpecRelease.toPlain (norm_[kParamRelease].load ());
	p.shape = normalizedToIndex (norm_[kParamShape].load (), kShapeCount);
	p.mode = normalizedToIndex (norm_[kParamMode].load (), kModeCount);
	p.detect = normalizedToIndex (norm_[kParamDetect].load (), kDetectCount);
	p.listen = normalizedToIndex (norm_[kParamListen].load (), kListenCount);
	dsp_.setParams (p);

	const int32 n = numIn < numOut ? numIn : numOut;
	float red = 0.0f, level = -200.0f;
	dsp_.process (in, out, n, numSamples, red, level);
	// 入力より出力のチャンネルが多い(モノラル→ステレオ)ことは base 側で起きないが、念のため
	for (int32 c = n; c < numOut; ++c)
		std::memcpy (out[c], out[0], sizeof (T) * static_cast<size_t> (numSamples));

	if (SharedState* s = shared ())
	{
		s->extra[kExtraReduction].update (red);
		s->extra[kExtraLevel].update (std::max (0.0f, level + kLevelOffset));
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
	if (data.symbolicSampleSize == kSample32)
		processBlock<Sample32> (inBus.channelBuffers32, outBus.channelBuffers32, inBus.numChannels,
		                        outBus.numChannels, data.numSamples, inBus.silenceFlags);
	else
		processBlock<Sample64> (inBus.channelBuffers64, outBus.channelBuffers64, inBus.numChannels,
		                        outBus.numChannels, data.numSamples, inBus.silenceFlags);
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
	if (s.readDouble (gain))
	{
		norm_[kParamOutputGain].store (gainDbToNormalized (gain));
		setOutputGainDb (normalizedToGainDb (gainDbToNormalized (gain)));
	}
	for (ParamID id : kDoubleParams)
	{
		double v;
		if (s.readDouble (v))
			norm_[id].store (specOf (id).toNormalized (v));
	}
	for (ParamID id : kIntParams)
	{
		int32 v;
		if (s.readInt32 (v))
			norm_[id].store (indexToNormalized (v, countOf (id)));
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
	for (ParamID id : kDoubleParams)
		s.writeDouble (specOf (id).toPlain (norm_[id].load ()));
	for (ParamID id : kIntParams)
		s.writeInt32 (normalizedToIndex (norm_[id].load (), countOf (id)));
	return kResultOk;
}

} // namespace DeEsser
