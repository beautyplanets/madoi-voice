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

namespace AutoAdapt {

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
	auto list = [this] (const TChar* title, ParamID id, std::initializer_list<const wchar_t*> names, int def) {
		auto* p = new StringListParameter (title, id, nullptr, ParameterInfo::kCanAutomate | ParameterInfo::kIsList);
		for (const wchar_t* n : names)
			p->appendString (reinterpret_cast<const TChar*> (n));
		const double norm = names.size () > 1 ? static_cast<double> (def) / (names.size () - 1) : 0.0;
		p->setNormalized (norm);
		p->getInfo ().defaultNormalizedValue = norm;
		parameters.addParameter (p);
	};
	// プリセットは持たない(仕様 6 章)
	list (STR16 ("Mode"), kParamMode, {L"Auto", L"Manual"}, kModeAuto);
	add (STR16 ("Analysis Time"), kParamAnalysisTime, STR16 ("s"), 1);
	add (STR16 ("Confidence Threshold"), kParamThreshold, STR16 ("%"), 0);
	// 手動確定のキーと再判定は画面のボタンから(自動操作の対象にしない)
	add (STR16 ("Manual Key"), kParamManualKey, STR16 (""), 0, 0);
	parameters.addParameter (STR16 ("Re-analyze"), nullptr, 1, 0, 0, kParamReanalyze);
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
	restoreUiStateFromComponent (s);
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

void Controller::reanalyze ()
{
	setPlain (kParamManualKey, 0.0);
	setPlain (kParamReanalyze, getParamNormalized (kParamReanalyze) >= 0.5 ? 0.0 : 1.0);
}

void Controller::confirmKey (int tonic, int mode)
{
	setPlain (kParamManualKey, encodeKey (tonic, mode));
}

void Controller::clearManual ()
{
	setPlain (kParamManualKey, 0.0);
}

} // namespace AutoAdapt
