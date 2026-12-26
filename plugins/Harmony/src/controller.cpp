// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "controller.h"
#include "lang.h"

#include <initializer_list>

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

namespace Harmony {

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
	// 一覧のパラメータ。名前は画面の言語で出す(ホストの自動化の一覧などにも出る)
	auto list = [this] (const TChar* title, ParamID id, std::initializer_list<const wchar_t*> names, int def) {
		auto* p = new StringListParameter (title, id, nullptr, ParameterInfo::kCanAutomate | ParameterInfo::kIsList);
		for (const wchar_t* n : names)
			p->appendString (reinterpret_cast<const TChar*> (n));
		const double norm = names.size () > 1 ? static_cast<double> (def) / (names.size () - 1) : 0.0;
		p->setNormalized (norm);
		p->getInfo ().defaultNormalizedValue = norm;
		parameters.addParameter (p);
	};
	list (STR16 ("Key"), kParamKey, {L"C", L"C#", L"D", L"D#", L"E", L"F", L"F#", L"G", L"G#", L"A", L"A#", L"B"}, 0);
	list (STR16 ("Scale"), kParamScale,
	      {Madoi::tr (L"半音すべて", L"Chromatic"), Madoi::tr (L"メジャー", L"Major"), Madoi::tr (L"マイナー", L"Minor"),
	       Madoi::tr (L"和声短音階", L"Harmonic Minor")},
	      static_cast<int> (kSpecScale.def));
	const std::initializer_list<const wchar_t*> intervals = {
	    Madoi::tr (L"オフ", L"Off"),          Madoi::tr (L"3 度上", L"3rd up"),     Madoi::tr (L"4 度上", L"4th up"),
	    Madoi::tr (L"5 度上", L"5th up"),     Madoi::tr (L"6 度上", L"6th up"),     Madoi::tr (L"1 オクターブ上", L"Octave up"),
	    Madoi::tr (L"3 度下", L"3rd down"),   Madoi::tr (L"4 度下", L"4th down"),   Madoi::tr (L"5 度下", L"5th down"),
	    Madoi::tr (L"6 度下", L"6th down"),   Madoi::tr (L"1 オクターブ下", L"Octave down")};
	list (STR16 ("Voice 1"), kParamVoice1, intervals, static_cast<int> (kSpecVoice1.def));
	add (STR16 ("Level 1"), kParamLevel1, STR16 ("dB"), 1);
	add (STR16 ("Pan 1"), kParamPan1, STR16 (""), 0);
	list (STR16 ("Voice 2"), kParamVoice2, intervals, static_cast<int> (kSpecVoice2.def));
	add (STR16 ("Level 2"), kParamLevel2, STR16 ("dB"), 1);
	add (STR16 ("Pan 2"), kParamPan2, STR16 (""), 0);
	add (STR16 ("Dry"), kParamDry, STR16 ("dB"), 1);
	add (STR16 ("Formant Follow"), kParamFormant, STR16 ("%"), 0);
	add (STR16 ("Humanize"), kParamHumanize, STR16 ("%"), 0);
	add (STR16 ("Sensitivity"), kParamSensitivity, STR16 ("dB"), 1);
	add (STR16 ("Window"), kParamWindow, STR16 ("ms"), 0);
	list (STR16 ("Key Source"), kParamKeySource, {Madoi::tr (L"手動", L"Manual"), L"AutoAdapt"}, kKeyManual);
	// 「+」の判定に使う。キーと Key Source は曲ごとに決めるものなので、プリセットでは変えず判定にも入れない
	setPresetParams (kFirstSavedParam, static_cast<ParamID> (kNumParams), {kParamKey, kParamKeySource});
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
	// 版 1: ID 13 まで(processor.cpp と同じ読み方)
	if (version < 2)
	{
		setParamNormalized (kParamWindow, kSpecWindow.toNormalized (kWindowV1Ms));
		setParamNormalized (kParamKeySource, 0.0);
	}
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
	// Window(= 遅延)が 1ms 単位で変わったら、ホストに遅延の変更を知らせる
	auto ms = [] (ParamValue n) { return std::floor (kSpecWindow.toPlain (n) + 0.5); };
	const bool latencyChanged = tag == kParamWindow && ms (getParamNormalized (tag)) != ms (value);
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
	// キーと Key Source は曲ごとに決めるものなので、プリセットでは変えない
	for (ParamID id = kFirstSavedParam; id < static_cast<ParamID> (kNumParams); ++id)
		if (id != kParamKey && id != kParamKeySource)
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

} // namespace Harmony
