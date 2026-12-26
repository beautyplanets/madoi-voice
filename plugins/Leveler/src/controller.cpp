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

namespace Leveler {

tresult PLUGIN_API Controller::initialize (FUnknown* context)
{
	tresult result = ControllerBase::initialize (context);
	if (result != kResultOk)
		return result;

	auto add = [this] (const TChar* title, ParamID id, const TChar* units, int precision,
	                    int32 flags = ParameterInfo::kCanAutomate) {
		parameters.addParameter (new MappedParameter (title, id, specOf (id), units, precision, ParamFormat::Number, flags));
	};

	parameters.addParameter (STR16 ("Bypass"), nullptr, 1, 0,
	                         ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass, kParamBypass);
	addOutputGainParameter (kParamOutputGain);
	add (STR16 ("Target"), kParamTarget, STR16 ("dB"), 1);
	add (STR16 ("Range Down"), kParamRangeDown, STR16 ("dB"), 1);
	add (STR16 ("Range Up"), kParamRangeUp, STR16 ("dB"), 1);
	add (STR16 ("Sensitivity"), kParamSensitivity, STR16 ("dB"), 1);
	add (STR16 ("Speed"), kParamSpeed, STR16 ("ms"), 0);
	add (STR16 ("Music Follow"), kParamMusicFollow, STR16 ("%"), 0);
	add (STR16 ("Music Offset"), kParamMusicOffset, STR16 ("dB"), 1);
	// 今の補正量(プラグインが出す値。ホストの自動化で記録できる)
	add (STR16 ("Ride"), kParamRide, STR16 ("dB"), 2, ParameterInfo::kIsReadOnly);
	add (STR16 ("Amount"), kParamAmount, STR16 ("%"), 0);
	setPresetParams (kParamTarget, static_cast<ParamID> (kNumParams), {kParamRide}); // 「+」の判定に使う
	return kResultOk;
}

tresult PLUGIN_API Controller::setComponentState (IBStream* state)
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
		setParamNormalized (kParamBypass, bypass ? 1.0 : 0.0);
	if (s.readDouble (gain) && std::isfinite (gain))
		setParamNormalized (kParamOutputGain, gainDbToNormalized (gain));
	const int count = version >= 2 ? kNumSaved : kNumSavedV1;
	for (int i = 0; i < count; ++i)
	{
		double v;
		if (s.readDouble (v) && std::isfinite (v))
			setParamNormalized (kSavedIds[i], specOf (kSavedIds[i]).toNormalized (v));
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

void Controller::applyPreset (const Preset& p)
{
	for (int i = 0; i < kNumSaved; ++i)
		editParam (this, kSavedIds[i], specOf (kSavedIds[i]).toNormalized (p.values[i]));
	presetName_ = p.name;
	// 組み込みプリセット(一覧の要素そのもの)なら番号を覚える。保存時は番号で残し、開いたときの言語で名前を出す
	const auto& builtins = builtinPresets ();
	presetKind_ = (!builtins.empty () && &p >= builtins.data () && &p < builtins.data () + builtins.size ())
	                  ? static_cast<int> (&p - builtins.data ())
	                  : Madoi::PresetLabel::kNamed;
	presetChanged ();
}

std::vector<Madoi::PresetLabel> Controller::presetLabels () const
{
	Madoi::PresetLabel l;
	l.kind = presetKind_;
	l.name = presetName_;
	fillPresetSnapshot (l);
	return {l};
}

void Controller::restorePresetLabels (const std::vector<Madoi::PresetLabel>& labels)
{
	if (labels.empty ())
		return;
	const Madoi::PresetLabel& l = labels[0];
	const auto& builtins = builtinPresets ();
	if (l.kind >= 0 && static_cast<size_t> (l.kind) < builtins.size ())
	{
		presetKind_ = l.kind;
		presetName_ = builtins[static_cast<size_t> (l.kind)].name;
	}
	else if (l.kind == Madoi::PresetLabel::kNamed && !l.name.empty ())
	{
		presetKind_ = Madoi::PresetLabel::kNamed;
		presetName_ = l.name;
	}
	else
	{
		presetKind_ = Madoi::PresetLabel::kDefault;
		presetName_ = defaultPresetName ();
	}
	restorePresetSnapshot (l);
}

Preset Controller::currentAsPreset (const std::wstring& name)
{
	Preset p;
	p.name = name;
	for (int i = 0; i < kNumSaved; ++i)
		p.values[i] = plain (kSavedIds[i]);
	return p;
}

} // namespace Leveler
