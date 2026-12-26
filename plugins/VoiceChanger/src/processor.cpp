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

namespace VoiceChanger {

namespace {
// 無音近くの非正規化数で重くならないように(FTZ / DAZ)
struct ScopedFlushDenormals
{
	unsigned int old;
	ScopedFlushDenormals () : old (_mm_getcsr ()) { _mm_setcsr (old | 0x8040); }
	~ScopedFlushDenormals () { _mm_setcsr (old); }
};
constexpr int kChunk = 1024; // 1 回にエンジンへ渡す最大のサンプル数
} // namespace

Processor::Processor ()
{
	setControllerClass (kControllerUID);
	for (auto& n : norm_)
		n.store (0.0);
	norm_[kParamOutputGain].store (gainDbToNormalized (0.0));
	for (ParamID id = kFirstSavedParam; id < static_cast<ParamID> (kNumParams); ++id)
		norm_[id].store (specOf (id).defNormalized ());
	monoIn_.assign (kChunk, 0.0f);
	monoOut_.assign (kChunk, 0.0f);
}

tresult PLUGIN_API Processor::setupProcessing (ProcessSetup& setup)
{
	if (setup.sampleRate > 0)
		engine_.prepare (setup.sampleRate);
	return ProcessorBase::setupProcessing (setup);
}

tresult PLUGIN_API Processor::setActive (TBool state)
{
	if (state)
		engine_.reset ();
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
void Processor::processBlock (T** in, T** out, int32 numIn, int32 numOut, int32 numSamples)
{
	ScopedFlushDenormals ftz;
	pushInput (in, numIn, numSamples, 0);

	auto v = [this] (ParamID id) { return specOf (id).toPlain (norm_[id].load ()); };
	EngineParams p;
	p.bypass = norm_[kParamBypass].load () >= 0.5;
	p.pitchSt = v (kParamPitch);
	p.formant = v (kParamFormant);
	p.lowCompress = 1.0 - v (kParamLift) / 100.0;
	p.h1Db = v (kParamH1);
	p.h2Db = v (kParamH2);
	p.lowShelfDb = v (kParamLowShelf);
	p.highShelfDb = v (kParamHighShelf);
	p.breathDb = v (kParamBreath);
	p.hpfRatio = v (kParamHpf);
	p.mix = v (kParamMix) / 100.0;
	engine_.setParams (p);

	// 左右を平均したモノラルで処理し、出力の全チャンネルに同じ音を出す
	// (in と out が同じバッファのこともあるので、先にモノラルへ写す)
	for (int32 s = 0; s < numSamples; s += kChunk)
	{
		const int32 n = std::min (kChunk, numSamples - s);
		const double k = numIn > 0 ? 1.0 / numIn : 0.0;
		for (int32 i = 0; i < n; ++i)
		{
			double acc = 0.0;
			for (int32 c = 0; c < numIn; ++c)
				acc += in[c][s + i];
			monoIn_[i] = static_cast<float> (acc * k);
		}
		engine_.process (monoIn_.data (), monoOut_.data (), n);
		for (int32 c = 0; c < numOut; ++c)
			for (int32 i = 0; i < n; ++i)
				out[c][s + i] = static_cast<T> (monoOut_[i]);
	}
	finishOutput (out, numOut, numSamples);

	if (Madoi::SharedState* sh = shared ())
	{
		const FrameInfo& f = engine_.lastFrame ();
		sh->extra[kExtraInF0].update (static_cast<float> (f.inF0));
		sh->extra[kExtraOutF0].update (static_cast<float> (p.bypass ? 0.0 : f.outF0));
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
	// 遅延のぶん出力が続くので、無音でも処理する
	if (data.symbolicSampleSize == kSample32)
		processBlock<Sample32> (inBus.channelBuffers32, outBus.channelBuffers32, inBus.numChannels,
		                        outBus.numChannels, data.numSamples);
	else
		processBlock<Sample64> (inBus.channelBuffers64, outBus.channelBuffers64, inBus.numChannels,
		                        outBus.numChannels, data.numSamples);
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

} // namespace VoiceChanger
