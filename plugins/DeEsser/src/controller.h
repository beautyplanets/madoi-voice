// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controllerbase.h"
#include "plugids.h"

namespace DeEsser {

class Controller : public Madoi::ControllerBase
{
public:
	static Steinberg::FUnknown* createInstance (void*)
	{
		return static_cast<Steinberg::Vst::IEditController*> (new Controller ());
	}

	Steinberg::tresult PLUGIN_API initialize (Steinberg::FUnknown* context) override;
	Steinberg::tresult PLUGIN_API setComponentState (Steinberg::IBStream* state) override;
	Steinberg::IPlugView* PLUGIN_API createView (Steinberg::FIDString name) override;

	// 画面用
	double plain (Steinberg::Vst::ParamID id) { return specOf (id).toPlain (getParamNormalized (id)); }
	int index (Steinberg::Vst::ParamID id) { return Madoi::normalizedToIndex (getParamNormalized (id), countOf (id)); }
	void setPlain (Steinberg::Vst::ParamID id, double v);
	void setIndex (Steinberg::Vst::ParamID id, int i);
};

} // namespace DeEsser
