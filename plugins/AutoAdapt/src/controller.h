// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controllerbase.h"
#include "plugids.h"

#include <string>
#include <vector>

#include "lang.h"

namespace AutoAdapt {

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
	void setPlain (Steinberg::Vst::ParamID id, double v);

	// 画面のボタン
	void reanalyze ();                      // 再判定(手動確定を外して、その時点から判定し直す)
	void confirmKey (int tonic, int mode);  // このキーで確定(手動確定として渡す)
	void clearManual ();                    // 手動確定を外す(自動に戻す。判定はし直さない)
};

} // namespace AutoAdapt
