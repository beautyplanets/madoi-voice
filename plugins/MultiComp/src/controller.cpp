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

namespace MultiComp {

tresult PLUGIN_API Controller::initialize (FUnknown* context)
{
	tresult result = ControllerBase::initialize (context);
	if (result != kResultOk)
		return result;

	auto add = [this] (const TChar* title, ParamID id, const TChar* units, int precision,
	                    ParamFormat fmt = ParamFormat::Number) {
		parameters.addParameter (new MappedParameter (title, id, specOf (id), units, precision, fmt));
	};

	parameters.addParameter (STR16 ("Bypass"), nullptr, 1, 0,
	                         ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass, kParamBypass);
	addOutputGainParameter (kParamOutputGain);
	add (STR16 ("Crossover Low"), kParamXoverLow, STR16 ("Hz"), 0, ParamFormat::Freq);
	add (STR16 ("Crossover High"), kParamXoverHigh, STR16 ("Hz"), 0, ParamFormat::Freq);
	add (STR16 ("Knee"), kParamKnee, STR16 ("dB"), 1);
	add (STR16 ("Master"), kParamMaster, STR16 ("dB"), 1);
	static const char16_t* names[kBands][kBandStride] = {
	    {u"Low Threshold", u"Low Ratio", u"Low Attack", u"Low Release", u"Low Detection", u"Low Gain", u"Low Active", u"Low Solo"},
	    {u"Mid Threshold", u"Mid Ratio", u"Mid Attack", u"Mid Release", u"Mid Detection", u"Mid Gain", u"Mid Active", u"Mid Solo"},
	    {u"High Threshold", u"High Ratio", u"High Attack", u"High Release", u"High Detection", u"High Gain", u"High Active", u"High Solo"},
	};
	for (int k = 0; k < kBands; ++k)
	{
		auto t = [&] (int i) { return reinterpret_cast<const TChar*> (names[k][i]); };
		add (t (kBandThreshold), bandParam (k, kBandThreshold), STR16 ("dB"), 1);
		add (t (kBandRatio), bandParam (k, kBandRatio), STR16 (":1"), 1);
		add (t (kBandAttack), bandParam (k, kBandAttack), STR16 ("ms"), 1);
		add (t (kBandRelease), bandParam (k, kBandRelease), STR16 ("ms"), 0);
		auto* p = new StringListParameter (t (kBandDetect), bandParam (k, kBandDetect), nullptr,
		                                   ParameterInfo::kCanAutomate | ParameterInfo::kIsList);
		p->appendString (STR16 ("Peak"));
		p->appendString (STR16 ("RMS"));
		parameters.addParameter (p);
		add (t (kBandGain), bandParam (k, kBandGain), STR16 ("dB"), 1);
		parameters.addParameter (t (kBandActive), nullptr, 1, 1.0, ParameterInfo::kCanAutomate, bandParam (k, kBandActive));
		parameters.addParameter (t (kBandSolo), nullptr, 1, 0.0, ParameterInfo::kCanAutomate, bandParam (k, kBandSolo));
	}
	setPresetParams (kFirstSavedParam, static_cast<ParamID> (kNumParams), {bandParam (0, kBandSolo), bandParam (1, kBandSolo), bandParam (2, kBandSolo)}); // 「+」の判定に使う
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
	for (ParamID id = kFirstSavedParam; id < static_cast<ParamID> (kNumParams); ++id)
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

} // namespace MultiComp
