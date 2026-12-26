// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "controller.h"

#include "editorview.h"
#include "mappedparam.h"
#include "widgets.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"

#include <cmath>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Madoi;

namespace Reverb {

tresult PLUGIN_API Controller::initialize (FUnknown* context)
{
	tresult result = ControllerBase::initialize (context);
	if (result != kResultOk)
		return result;

	auto add = [this] (const TChar* title, ParamID id, const TChar* units, int precision,
	                    ParamFormat fmt = ParamFormat::Number) {
		parameters.addParameter (new MappedParameter (title, id, specOf (id), units, precision, fmt));
	};
	auto addSwitch = [this] (const TChar* title, ParamID id) {
		parameters.addParameter (title, nullptr, 1, 1.0, ParameterInfo::kCanAutomate, id);
	};

	parameters.addParameter (STR16 ("Bypass"), nullptr, 1, 0,
	                         ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass, kParamBypass);
	addOutputGainParameter (kParamOutputGain);
	add (STR16 ("Room Size"), kParamRoomSize, STR16 ("m3"), 0);
	add (STR16 ("Distance"), kParamDistance, STR16 ("m"), 2);
	add (STR16 ("Dimension"), kParamDimension, nullptr, 2);
	addSwitch (STR16 ("Link"), kParamLink);
	add (STR16 ("Balance"), kParamBalance, STR16 ("dB"), 1);
	add (STR16 ("Decay Time"), kParamDecay, STR16 ("s"), 2);
	add (STR16 ("Pre-Delay"), kParamPreDelay, STR16 ("ms"), 1);
	add (STR16 ("Density"), kParamDensity, nullptr, 3);
	add (STR16 ("ER Low Cut"), kParamErLowCut, STR16 ("Hz"), 0, ParamFormat::Freq);
	add (STR16 ("Rev Shelf"), kParamRevShelf, STR16 ("dB"), 1);
	add (STR16 ("ER Absorb"), kParamErAbsorb, STR16 ("dB"), 1);
	add (STR16 ("Hi Freq"), kParamHiFreq, STR16 ("Hz"), 0, ParamFormat::Freq);
	add (STR16 ("LF Damp Freq"), kParamLfFreq, STR16 ("Hz"), 0, ParamFormat::Freq);
	add (STR16 ("LF Ratio"), kParamLfRatio, STR16 ("x"), 2);
	add (STR16 ("HF Ratio"), kParamHfRatio, STR16 ("x"), 2);
	add (STR16 ("HF Damp Freq"), kParamHfFreq, STR16 ("Hz"), 0, ParamFormat::Freq);
	addSwitch (STR16 ("Direct"), kParamDirectOn);
	add (STR16 ("Direct Gain"), kParamDirectGain, STR16 ("dB"), 1);
	addSwitch (STR16 ("Early Ref"), kParamEarlyOn);
	add (STR16 ("Early Ref Gain"), kParamEarlyGain, STR16 ("dB"), 1);
	addSwitch (STR16 ("Reverb"), kParamReverbOn);
	add (STR16 ("Reverb Gain"), kParamReverbGain, STR16 ("dB"), 1);
	add (STR16 ("Duck Amount"), kParamDuckAmount, STR16 ("%"), 0);
	add (STR16 ("Duck Sensitivity"), kParamDuckSens, STR16 ("%"), 0);
	add (STR16 ("Duck Release"), kParamDuckRelease, STR16 ("ms"), 0);
	setPresetParams (kFirstSavedParam, static_cast<ParamID> (kNumParams)); // 「+」の判定に使う
	return kResultOk;
}

tresult PLUGIN_API Controller::setComponentState (IBStream* state)
{
	if (!state)
		return kResultFalse;
	IBStreamer s (state, kLittleEndian);
	int32 version = 0;
	if (!s.readInt32 (version) || version < 2)
		return kResultOk; // 版 1 は構成が違うので初期値のまま
	int8 bypass = 0;
	double gain = 0.0;
	if (s.readInt8 (bypass))
		setParamNormalized (kParamBypass, bypass ? 1.0 : 0.0);
	if (s.readDouble (gain) && std::isfinite (gain))
		setParamNormalized (kParamOutputGain, gainDbToNormalized (gain));
	// 版 2 にはダッキング(ID 24〜26)が無い(processor.cpp と同じ読み方)
	const ParamID end = static_cast<ParamID> (version >= 3 ? kNumParams : kNumParamsV2);
	for (ParamID id = kFirstSavedParam; id < end; ++id)
	{
		double v;
		if (s.readDouble (v) && std::isfinite (v))
			setParamNormalized (id, specOf (id).toNormalized (v));
	}
	restoreUiStateFromComponent (s); // 末尾にプリセット名があれば戻す
	return kResultOk;
}

IPlugView* PLUGIN_API Controller::createView (FIDString name)
{
	if (name && std::strcmp (name, ViewType::kEditor) == 0)
		return new EditorView (this);
	return nullptr;
}

void Controller::setPlain (ParamID id, double v)
{
	editParam (this, id, specOf (id).toNormalized (specOf (id).clamp (v)));
}

void Controller::toggle (ParamID id)
{
	editParam (this, id, on (id) ? 0.0 : 1.0);
}

void Controller::applyPreset (const Preset& p)
{
	for (ParamID id = kFirstSavedParam; id < static_cast<ParamID> (kNumParams); ++id)
	{
		const double v = p.values[id - kFirstSavedParam];
		editParam (this, id, isSwitch (id) ? (v >= 0.5 ? 1.0 : 0.0) : specOf (id).toNormalized (v));
	}
	presetName_ = p.name;
	// 組み込みプリセット(一覧の要素そのもの)なら番号を覚える。保存時は番号で残し、開いたときの言語で名前を出す
	const auto& builtins = builtinPresets ();
	presetKind_ = (!builtins.empty () && &p >= builtins.data () && &p < builtins.data () + builtins.size ())
	                  ? static_cast<int> (&p - builtins.data ())
	                  : PresetLabel::kNamed;
	presetChanged ();
}

std::vector<PresetLabel> Controller::presetLabels () const
{
	PresetLabel l;
	l.kind = presetKind_;
	l.name = presetName_;
	fillPresetSnapshot (l);
	return {l};
}

void Controller::restorePresetLabels (const std::vector<PresetLabel>& labels)
{
	if (labels.empty ())
		return;
	const PresetLabel& l = labels[0];
	const auto& builtins = builtinPresets ();
	if (l.kind >= 0 && static_cast<size_t> (l.kind) < builtins.size ())
	{
		presetKind_ = l.kind;
		presetName_ = builtins[static_cast<size_t> (l.kind)].name;
	}
	else if (l.kind == PresetLabel::kNamed && !l.name.empty ())
	{
		presetKind_ = PresetLabel::kNamed;
		presetName_ = l.name;
	}
	else
	{
		presetKind_ = PresetLabel::kDefault;
		presetName_ = defaultPresetName ();
	}
	restorePresetSnapshot (l);
}

Preset Controller::currentAsPreset (const std::wstring& name)
{
	Preset p;
	p.name = name;
	for (ParamID id = kFirstSavedParam; id < static_cast<ParamID> (kNumParams); ++id)
		p.values[id - kFirstSavedParam] = isSwitch (id) ? (on (id) ? 1.0 : 0.0) : plain (id);
	return p;
}

} // namespace Reverb
