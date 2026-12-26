// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "processor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <xmmintrin.h>

#include <cmath>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Madoi;

namespace Reverb {

namespace {
// 残響の尾が小さくなったときの非正規化数で重くならないように(FTZ / DAZ)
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
	auto on = [this] (ParamID id) { return norm_[id].load () >= 0.5; };
	Params p;
	p.bypass = on (kParamBypass);
	p.roomSize = v (kParamRoomSize);
	p.distance = v (kParamDistance);
	p.dimension = v (kParamDimension);
	p.link = on (kParamLink);
	p.balance = v (kParamBalance);
	p.decay = v (kParamDecay);
	p.preDelay = v (kParamPreDelay);
	p.density = v (kParamDensity);
	p.erLowCut = v (kParamErLowCut);
	p.revShelf = v (kParamRevShelf);
	p.erAbsorb = v (kParamErAbsorb);
	p.hiFreq = v (kParamHiFreq);
	p.lfFreq = v (kParamLfFreq);
	p.lfRatio = v (kParamLfRatio);
	p.hfRatio = v (kParamHfRatio);
	p.hfFreq = v (kParamHfFreq);
	p.directOn = on (kParamDirectOn);
	p.directGain = v (kParamDirectGain);
	p.earlyOn = on (kParamEarlyOn);
	p.earlyGain = v (kParamEarlyGain);
	p.reverbOn = on (kParamReverbOn);
	p.reverbGain = v (kParamReverbGain);
	p.duckAmount = v (kParamDuckAmount);
	p.duckSens = v (kParamDuckSens);
	p.duckRelease = v (kParamDuckRelease);
	dsp_.setParams (p);

	const int32 n = numIn < numOut ? numIn : numOut;
	dsp_.process (in, out, n, numSamples);
	for (int32 c = n; c < numOut; ++c)
		std::memcpy (out[c], out[0], sizeof (T) * static_cast<size_t> (numSamples));
	if (SharedState* sh = shared ())
	{
		sh->extra[kExtraDuck].update (static_cast<float> (dsp_.duckDb ()));
		sh->extra[kExtraSinging].update (dsp_.singing () ? 1.0f : 0.0f);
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
	// 入力が無音でも残響は続くので、silenceFlags は使わずに必ず処理する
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
	if (version < 2)
		return kResultOk; // 版 1 はパラメータの構成が違うので、初期値のまま
	int8 bypass = 0;
	double gain = 0.0;
	if (s.readInt8 (bypass))
		norm_[kParamBypass].store (bypass ? 1.0 : 0.0);
	if (s.readDouble (gain) && std::isfinite (gain))
	{
		norm_[kParamOutputGain].store (gainDbToNormalized (gain));
		setOutputGainDb (normalizedToGainDb (gainDbToNormalized (gain)));
	}
	// 版 2 にはダッキング(ID 24〜26)が無い。その場合ダッキングは初期値(量 0% = 何もしない)のまま
	const ParamID end = static_cast<ParamID> (version >= 3 ? kNumParams : kNumParamsV2);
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

} // namespace Reverb
