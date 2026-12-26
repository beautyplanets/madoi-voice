// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controllerbase.h"
#include "plugids.h"
#include "presets.h"

#include <string>
#include <vector>

#include "lang.h"

namespace MouthClick {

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
	// モードを変えたら遅延が変わるので、ホストに伝える
	Steinberg::tresult PLUGIN_API setParamNormalized (Steinberg::Vst::ParamID tag, Steinberg::Vst::ParamValue value) override;

	// 画面用
	double plain (Steinberg::Vst::ParamID id) { return specOf (id).toPlain (getParamNormalized (id)); }
	void setPlain (Steinberg::Vst::ParamID id, double v);

	// プリセット
	void applyPreset (const Preset& p);
	Preset currentAsPreset (const std::wstring& name);
	const std::wstring& presetName () const { return presetName_; }
	static const wchar_t* defaultPresetName () { return Madoi::tr (L"初期値", L"Default"); }
	// 画面に出す名前(プリセットからいじっていれば後ろに「+」)
	std::wstring presetDisplayName () const { return decoratePresetName (presetName_, presetParamsModified ()); }

	// プリセット名の保存と復元(ControllerBase が画面側の状態として保存する)
	std::vector<Madoi::PresetLabel> presetLabels () const override;
	void restorePresetLabels (const std::vector<Madoi::PresetLabel>& labels) override;

private:
	std::wstring presetName_ = defaultPresetName ();
	int presetKind_ = Madoi::PresetLabel::kDefault; // 組み込みなら番号
};

} // namespace MouthClick
