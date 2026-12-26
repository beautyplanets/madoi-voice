// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controllerbase.h"
#include "plugids.h"


namespace Loudness {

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
	bool on (Steinberg::Vst::ParamID id) { return getParamNormalized (id) >= 0.5; }
	void setPlain (Steinberg::Vst::ParamID id, double v);
	void toggle (Steinberg::Vst::ParamID id);

	// 統合値などのリセット(パラメータの値を反転させると、処理側がリセットする)
	void requestReset () { toggle (kParamReset); }
};

} // namespace Loudness
