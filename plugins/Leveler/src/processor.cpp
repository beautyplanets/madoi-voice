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

namespace Leveler {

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
	for (ParamID id : kSavedIds)
		norm_[id].store (specOf (id).defNormalized ());
	norm_[kParamRide].store (kSpecRide.defNormalized ());
}

tresult PLUGIN_API Processor::initialize (FUnknown* context)
{
	tresult result = ProcessorBase::initialize (context);
	if (result != kResultOk)
		return result;
	// サイドチェーン(音楽など)。ホストが有効にしたときだけ使う
	addAudioInput (STR16 ("Sidechain"), SpeakerArr::kStereo, kAux, 0);
	return kResultOk;
}

tresult PLUGIN_API Processor::setBusArrangements (SpeakerArrangement* inputs, int32 numIns, SpeakerArrangement* outputs,
                                                  int32 numOuts)
{
	auto ok = [] (SpeakerArrangement a) { return a == SpeakerArr::kMono || a == SpeakerArr::kStereo; };
	if (numOuts == 1 && (numIns == 1 || numIns == 2) && inputs[0] == outputs[0] && ok (inputs[0]) &&
	    (numIns == 1 || ok (inputs[1])))
		return AudioEffect::setBusArrangements (inputs, numIns, outputs, numOuts);
	return kResultFalse;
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
	{
		dsp_.reset ();
		lastRideSent_ = 1e9;
	}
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
		if (id < static_cast<ParamID> (kNumParams) && id != kParamRide)
			norm_[id].store (value);
		if (id == kParamOutputGain)
			setOutputGainDb (normalizedToGainDb (value));
	}
}

template <typename T>
void Processor::processBlock (T** in, T** out, int32 numIn, int32 numOut, T** key, int32 numKey, int32 numSamples,
                              Meter& m)
{
	ScopedFlushDenormals ftz;
	pushInput (in, numIn, numSamples, 0);

	auto v = [this] (ParamID id) { return specOf (id).toPlain (norm_[id].load ()); };
	Params p;
	p.bypass = norm_[kParamBypass].load () >= 0.5;
	p.target = v (kParamTarget);
	p.rangeDown = v (kParamRangeDown);
	p.rangeUp = v (kParamRangeUp);
	p.sensitivity = v (kParamSensitivity);
	p.speedMs = v (kParamSpeed);
	p.musicFollow = v (kParamMusicFollow);
	p.musicOffset = v (kParamMusicOffset);
	p.amount = v (kParamAmount);
	dsp_.setParams (p);

	const int32 n = numIn < numOut ? numIn : numOut;
	dsp_.process (in, out, n, key, numKey, numSamples, m);
	for (int32 c = n; c < numOut; ++c)
		std::memcpy (out[c], out[0], sizeof (T) * static_cast<size_t> (numSamples));
	if (SharedState* s = shared ())
	{
		s->extra[kExtraInLevel].update (std::max (0.0f, m.inLevel + kOffset));
		s->extra[kExtraRideMax].update (std::max (0.0f, m.rideMax + kOffset));
		s->extra[kExtraRideMinNeg].update (std::max (0.0f, kOffset - m.rideMin));
		s->extra[kExtraActive].update (m.active ? 1.0f : 0.0f);
		s->extra[kExtraOutLevel].update (std::max (0.0f, m.outLevel + kOffset));
		s->extra[kExtraMusicLevel].update (std::max (0.0f, m.musicLevel + kOffset));
		s->extra[kExtraTarget].update (std::max (0.0f, m.target + kOffset));
		s->extra[kExtraExternal].update (key && numKey > 0 ? 1.0f : 0.0f);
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
	AudioBusBuffers* keyBus = nullptr;
	if (data.numInputs > 1 && data.inputs[1].numChannels > 0)
	{
		BusList* list = getBusList (kAudio, kInput);
		if (list && list->size () > 1 && list->at (1)->isActive ())
			keyBus = &data.inputs[1];
	}
	Meter m;
	if (data.symbolicSampleSize == kSample32)
		processBlock<Sample32> (inBus.channelBuffers32, outBus.channelBuffers32, inBus.numChannels, outBus.numChannels,
		                        keyBus ? keyBus->channelBuffers32 : nullptr, keyBus ? keyBus->numChannels : 0,
		                        data.numSamples, m);
	else
		processBlock<Sample64> (inBus.channelBuffers64, outBus.channelBuffers64, inBus.numChannels, outBus.numChannels,
		                        keyBus ? keyBus->channelBuffers64 : nullptr, keyBus ? keyBus->numChannels : 0,
		                        data.numSamples, m);
	outBus.silenceFlags = 0;

	// 補正量を出力パラメータとしてホストへ(自動化の記録・MadoiRender のログ用)。0.05dB 以上変わったときだけ
	const double ride = dsp_.rideDb ();
	if (data.outputParameterChanges && std::fabs (ride - lastRideSent_) >= 0.05)
	{
		int32 qi = 0, pi = 0;
		if (IParamValueQueue* q = data.outputParameterChanges->addParameterData (kParamRide, qi))
		{
			const double n = kSpecRide.toNormalized (ride);
			q->addPoint (data.numSamples - 1, n, pi);
			norm_[kParamRide].store (n);
			lastRideSent_ = ride;
		}
	}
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
	const int count = version >= 2 ? kNumSaved : kNumSavedV1;
	for (int i = 0; i < count; ++i)
	{
		double v;
		if (s.readDouble (v) && std::isfinite (v))
			norm_[kSavedIds[i]].store (specOf (kSavedIds[i]).toNormalized (v));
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
	for (ParamID id : kSavedIds)
		s.writeDouble (specOf (id).toPlain (norm_[id].load ()));
	writeUiTail (s); // 画面側の状態(プリセット名)を末尾に
	return kResultOk;
}

} // namespace Leveler
