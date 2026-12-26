// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "autoadaptlink.h"
#include "dsp.h"
#include "processorbase.h"

#include <atomic>

namespace Harmony {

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
	Steinberg::uint32 PLUGIN_API getLatencySamples () override;
	Steinberg::uint32 PLUGIN_API getTailSamples () override { return 0; }
	Steinberg::tresult PLUGIN_API setState (Steinberg::IBStream* state) override;
	Steinberg::tresult PLUGIN_API getState (Steinberg::IBStream* state) override;

private:
	void readParameterChanges (Steinberg::Vst::IParameterChanges* changes);
	template <typename T>
	void processBlock (T** in, T** out, Steinberg::int32 numIn, Steinberg::int32 numOut, Steinberg::int32 numSamples,
	                   Steinberg::uint64 inSilence);

	Params makeParams ();

	std::atomic<double> norm_[kNumParams];
	Dsp dsp_;
	double sampleRate_ = 48000.0;
#ifdef _WIN32
	Madoi::AutoAdaptReader autoAdapt_;
#endif
	Madoi::AutoAdaptState keyState_; // 最後に読んだ AutoAdapt の状態
};

} // namespace Harmony
