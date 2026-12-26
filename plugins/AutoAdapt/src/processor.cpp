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

namespace AutoAdapt {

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
		engine_.prepare (setup.sampleRate);
	}
	return ProcessorBase::setupProcessing (setup);
}

tresult PLUGIN_API Processor::setActive (TBool state)
{
	if (state)
	{
		engine_.reset ();
#ifdef _WIN32
		writer_.open ();
#endif
		sincePublish_ = 1e9;
	}
#ifdef _WIN32
	else
		writer_.release (); // 止めたら未判定を書いて書き手を空ける(受け手は 3 秒待たずに止まり、ほかの AutoAdapt がすぐ引き継げる)
#endif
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

void Processor::publish ()
{
#ifdef _WIN32
	const Published pb = engine_.published ();
	// キーを渡していないときは、判定不可(確信度がしきい値未満)か未判定かを添える(AutoAdapt 仕様 v0.8)
	writer_.publish (pb.state, pb.tonic, pb.mode,
	                 pb.state == 0 && engine_.status () == kStatusLowConf ? Madoi::kAutoAdaptReasonUnable : Madoi::kAutoAdaptReasonNotYet);
#endif
}

template <typename T>
void Processor::processBlock (T** in, T** out, int32 numIn, int32 numOut, int32 numSamples, uint64 inSilence)
{
	ScopedFlushDenormals ftz;
	pushInput (in, numIn, numSamples, inSilence);

	auto v = [this] (ParamID id) { return specOf (id).toPlain (norm_[id].load ()); };
	Params p;
	p.bypass = norm_[kParamBypass].load () >= 0.5;
	p.mode = v (kParamMode) >= 0.5 ? kModeManual : kModeAuto;
	p.analysisSec = v (kParamAnalysisTime);
	p.thresholdPercent = v (kParamThreshold);
	p.manualKey = static_cast<int> (std::lround (v (kParamManualKey)));
	p.reanalyzeToggle = norm_[kParamReanalyze].load () >= 0.5 ? 1 : 0;
	engine_.setParams (p);

	// 音はそのまま通す(出力ゲインは finishOutput で)
	const int32 n = numIn < numOut ? numIn : numOut;
	for (int32 c = 0; c < n; ++c)
		if (out[c] != in[c])
			std::memcpy (out[c], in[c], sizeof (T) * static_cast<size_t> (numSamples));
	for (int32 c = n; c < numOut; ++c)
		std::memcpy (out[c], out[0], sizeof (T) * static_cast<size_t> (numSamples));

	// 判定は左右の平均で
	Meter m;
	float mono[512];
	for (int32 done = 0; done < numSamples;)
	{
		const int32 len = std::min<int32> (512, numSamples - done);
		for (int32 i = 0; i < len; ++i)
		{
			double sum = 0.0;
			for (int32 c = 0; c < numIn; ++c)
				sum += static_cast<double> (in[c][done + i]);
			mono[i] = static_cast<float> (numIn > 0 ? sum / numIn : 0.0);
		}
		engine_.process (mono, len, m);
		done += len;
	}
	sincePublish_ += numSamples / sampleRate_;
	if (sincePublish_ >= 0.1) // 10 回 / 秒
	{
		sincePublish_ = 0.0;
		publish ();
	}

	if (SharedState* s = shared ())
	{
		const Published pb = engine_.published ();
#ifdef _WIN32
		const bool blocked = writer_.blocked ();
#else
		const bool blocked = false;
#endif
		s->extra[kExtraStatus].update (1.0f + static_cast<float> (blocked ? static_cast<int> (kStatusOtherOwner) : m.status));
		s->extra[kExtraDetected].update (m.hasResult ? static_cast<float> (encodeKey (m.tonic, m.mode)) : 0.5f);
		s->extra[kExtraConf].update (1.0f + static_cast<float> (m.confidence * 100.0));
		s->extra[kExtraProgress].update (1.0f + static_cast<float> (m.progress * 100.0));
		s->extra[kExtraApplied].update (pb.state && !blocked ? static_cast<float> (encodeKey (pb.tonic, pb.mode) + 100 * pb.state) : 0.5f);
		s->extra[kExtraLevel].update (std::max (0.0f, m.levelDb + kOffset));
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
	// 無音の長さで曲の切れ目を見るので、無音でも処理する
	if (data.symbolicSampleSize == kSample32)
		processBlock<Sample32> (inBus.channelBuffers32, outBus.channelBuffers32, inBus.numChannels, outBus.numChannels,
		                        data.numSamples, 0);
	else
		processBlock<Sample64> (inBus.channelBuffers64, outBus.channelBuffers64, inBus.numChannels, outBus.numChannels,
		                        data.numSamples, 0);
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

} // namespace AutoAdapt
