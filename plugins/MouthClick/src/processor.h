// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "dsp.h"
#include "processorbase.h"

#include <atomic>

namespace MouthClick {

class Processor : public Madoi::ProcessorBase
{
public:
	Processor ();

	static Steinberg::FUnknown* createInstance (void*)
	{
		return static_cast<Steinberg::Vst::IAudioProcessor*> (new Processor ());
	}

	Steinberg::tresult PLUGIN_API setupProcessing (Steinberg::Vst::ProcessSetup& setup) override;
	Steinberg::tresult PLUGIN_API setActive (Steinberg::TBool state) override;
	Steinberg::tresult PLUGIN_API process (Steinberg::Vst::ProcessData& data) override;
	// 遅延は今のモードの先読み(パラメータから求める。処理側は次のブロックでそのモードに切り替わる)
	Steinberg::uint32 PLUGIN_API getLatencySamples () override;
	Steinberg::uint32 PLUGIN_API getTailSamples () override { return getLatencySamples (); }
	Steinberg::tresult PLUGIN_API setState (Steinberg::IBStream* state) override;
	Steinberg::tresult PLUGIN_API getState (Steinberg::IBStream* state) override;

private:
	void readParameterChanges (Steinberg::Vst::IParameterChanges* changes);
	template <typename T>
	void processBlock (T** in, T** out, Steinberg::int32 numIn, Steinberg::int32 numOut, Steinberg::int32 numSamples,
	                   Steinberg::uint64 inSilence);

	std::atomic<double> norm_[kNumParams];
	Dsp dsp_;
	double sampleRate_ = 48000.0;
	int currentMode () const { return norm_[kParamMode].load () >= 0.5 ? kModeSong : kModeTalk; }
};

} // namespace MouthClick
