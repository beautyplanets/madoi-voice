// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "controller.h"
#include "plugids.h"
#include "processor.h"
#include "version.h"

#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"

using namespace Steinberg::Vst;

// classFlags は 0(kDistributable を付けない)。
// Processor と Controller が同じプロセスにいる前提で、共有メモリのポインタを渡しているため。
BEGIN_FACTORY_DEF (BREATH_VENDOR, BREATH_URL, BREATH_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Breath::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            BREATH_NAME,
	            0,
	            BREATH_CATEGORY,
	            BREATH_VERSION_STR,
	            kVstVersionString,
	            Breath::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Breath::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            BREATH_NAME "Controller",
	            0,
	            "",
	            BREATH_VERSION_STR,
	            kVstVersionString,
	            Breath::Controller::createInstance)

END_FACTORY
