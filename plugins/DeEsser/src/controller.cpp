// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "controller.h"

#include "editorview.h"
#include "mappedparam.h"
#include "widgets.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"

#include <cstring>
#include <initializer_list>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Madoi;

namespace DeEsser {

namespace {
void addList (ParameterContainer& params, const TChar* title, ParamID id, std::initializer_list<const TChar*> items,
              int def)
{
	auto* p = new StringListParameter (title, id, nullptr, ParameterInfo::kCanAutomate | ParameterInfo::kIsList);
	for (const TChar* s : items)
		p->appendString (s);
	p->getInfo ().defaultNormalizedValue = indexToNormalized (def, static_cast<int> (items.size ()));
	p->setNormalized (p->getInfo ().defaultNormalizedValue);
	params.addParameter (p);
}
} // namespace

tresult PLUGIN_API Controller::initialize (FUnknown* context)
{
	tresult result = ControllerBase::initialize (context);
	if (result != kResultOk)
		return result;

	parameters.addParameter (STR16 ("Bypass"), nullptr, 1, 0,
	                         ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass, kParamBypass);
	addOutputGainParameter (kParamOutputGain);
	parameters.addParameter (new MappedParameter (STR16 ("Frequency"), kParamFreq, kSpecFreq, STR16 ("Hz"), 0, ParamFormat::Freq));
	parameters.addParameter (new MappedParameter (STR16 ("Width"), kParamWidth, kSpecWidth, STR16 ("oct"), 2));
	parameters.addParameter (new MappedParameter (STR16 ("Threshold"), kParamThreshold, kSpecThreshold, STR16 ("dB"), 1));
	parameters.addParameter (new MappedParameter (STR16 ("Range"), kParamRange, kSpecRange, STR16 ("dB"), 1));
	parameters.addParameter (new MappedParameter (STR16 ("Release"), kParamRelease, kSpecRelease, STR16 ("ms"), 0));
	addList (parameters, STR16 ("Shape"), kParamShape, {STR16 ("Bell"), STR16 ("High")}, kDefShape);
	addList (parameters, STR16 ("Mode"), kParamMode, {STR16 ("Split"), STR16 ("Wideband")}, kDefMode);
	addList (parameters, STR16 ("Detection"), kParamDetect, {STR16 ("Absolute"), STR16 ("Relative")}, kDefDetect);
	addList (parameters, STR16 ("Listen"), kParamListen, {STR16 ("Off"), STR16 ("Removed"), STR16 ("Sidechain")}, kDefListen);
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
	if (s.readDouble (gain))
		setParamNormalized (kParamOutputGain, gainDbToNormalized (gain));
	for (ParamID id : kDoubleParams)
	{
		double v;
		if (s.readDouble (v))
			setParamNormalized (id, specOf (id).toNormalized (v));
	}
	for (ParamID id : kIntParams)
	{
		int32 v;
		if (s.readInt32 (v))
			setParamNormalized (id, indexToNormalized (v, countOf (id)));
	}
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
	editParam (this, id, specOf (id).toNormalized (v));
}

void Controller::setIndex (ParamID id, int i)
{
	editParam (this, id, indexToNormalized (i, countOf (id)));
}

} // namespace DeEsser
