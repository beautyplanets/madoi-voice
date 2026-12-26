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

namespace DeRev {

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
	add (STR16 ("Tail Amount"), kParamTailAmount, STR16 ("%"), 0);
	add (STR16 ("Box Amount"), kParamBoxAmount, STR16 ("%"), 0);
	add (STR16 ("Window"), kParamWindow, STR16 ("ms"), 0);
	add (STR16 ("Room"), kParamRoom, STR16 ("s"), 2);
	add (STR16 ("Box Frequency"), kParamBoxFreq, STR16 ("Hz"), 0);
	parameters.addParameter (STR16 ("Detector Listen"), nullptr, 1, 0, ParameterInfo::kCanAutomate, kParamListen);
	add (STR16 ("Sensitivity"), kParamSensitivity, STR16 ("%"), 0);
	// 「+」の判定に使う。部屋に合わせる 2 つ(残響時間・箱鳴りの中心)はプリセットに含めないので、変えても「+」にしない
	setPresetParams (kFirstSavedParam, static_cast<ParamID> (kNumParams), {kParamListen, kParamRoom, kParamBoxFreq});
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
	// 版 1: ID 7 まで。敏感さは 50%(版 1 と同じ判定)
	if (version < 2)
		setParamNormalized (kParamSensitivity, kSpecSensitivity.defNormalized ());
	const ParamID end = static_cast<ParamID> (version >= 2 ? kNumParams : kNumParamsV1);
	for (ParamID id = kFirstSavedParam; id < end; ++id)
	{
		double v;
		if (s.readDouble (v) && std::isfinite (v))
			setParamNormalized (id, specOf (id).toNormalized (v));
	}
	restoreUiStateFromComponent (s); // 末尾にプリセット名があれば戻す
	return kResultOk;
}

tresult PLUGIN_API Controller::setParamNormalized (ParamID tag, ParamValue value)
{
	bool latencyChanged = false;
	if (tag == kParamWindow)
	{
		// 遅延はサンプルレートで変わる。よく使うレートのどれかで長さが変われば伝える
		const double before = kSpecWindow.toPlain (getParamNormalized (tag)), after = kSpecWindow.toPlain (value);
		for (double sr : {44100.0, 48000.0, 88200.0, 96000.0})
			latencyChanged = latencyChanged || fftSizeFor (before, sr) != fftSizeFor (after, sr);
	}
	const tresult r = ControllerBase::setParamNormalized (tag, value);
	if (latencyChanged && componentHandler)
		componentHandler->restartComponent (kLatencyChanged);
	return r;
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
	// 「引いている成分だけを聞く」は確かめるためのもの、残響時間・箱鳴りの中心は部屋に合わせるものなので、プリセットでは変えない
	for (ParamID id = kFirstSavedParam; id < static_cast<ParamID> (kNumParams); ++id)
		if (id != kParamListen && id != kParamRoom && id != kParamBoxFreq)
			editParam (this, id, specOf (id).toNormalized (p.values[id - kFirstSavedParam]));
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
	for (ParamID id = kFirstSavedParam; id < static_cast<ParamID> (kNumParams); ++id)
		p.values[id - kFirstSavedParam] = plain (id);
	return p;
}

} // namespace DeRev
