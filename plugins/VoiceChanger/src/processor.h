// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "plugids.h"
#include "processorbase.h"
#include "voiceengine.h"

#include <atomic>
#include <vector>

namespace VoiceChanger {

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
	Steinberg::uint32 PLUGIN_API getLatencySamples () override
	{
		return static_cast<Steinberg::uint32> (engine_.latencySamples ());
	}
	Steinberg::uint32 PLUGIN_API getTailSamples () override
	{
		return static_cast<Steinberg::uint32> (engine_.latencySamples ());
	}
	Steinberg::tresult PLUGIN_API setState (Steinberg::IBStream* state) override;
	Steinberg::tresult PLUGIN_API getState (Steinberg::IBStream* state) override;

private:
	void readParameterChanges (Steinberg::Vst::IParameterChanges* changes);
	template <typename T>
	void processBlock (T** in, T** out, Steinberg::int32 numIn, Steinberg::int32 numOut,
	                   Steinberg::int32 numSamples);

	std::atomic<double> norm_[kNumParams];
	VoiceEngine engine_;
	std::vector<float> monoIn_, monoOut_;
};

} // namespace VoiceChanger
