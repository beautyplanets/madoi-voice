// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controllerbase.h"
#include "plugids.h"
#include "presets.h"

#include <string>
#include "lang.h"

namespace Reverb {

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

	// プリセット
	void applyPreset (const Preset& p);
	Preset currentAsPreset (const std::wstring& name);
	const std::wstring& presetName () const { return presetName_; }
	// 画面に出す名前(プリセットからいじっていれば後ろに「+」)
	std::wstring presetDisplayName () const { return decoratePresetName (presetName_, presetParamsModified ()); }
	static const wchar_t* defaultPresetName () { return Madoi::tr (L"初期値(配信ナチュラル)", L"Default (natural for streaming)"); }

	// プリセット名の保存と復元(ControllerBase の getState / setState から呼ばれる)
	std::vector<Madoi::PresetLabel> presetLabels () const override;
	void restorePresetLabels (const std::vector<Madoi::PresetLabel>& labels) override;

private:
	std::wstring presetName_ = defaultPresetName ();
	int presetKind_ = Madoi::PresetLabel::kDefault; // 組み込みなら番号
};

} // namespace Reverb
