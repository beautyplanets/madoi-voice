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
BEGIN_FACTORY_DEF (DOUBLER_VENDOR, DOUBLER_URL, DOUBLER_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Doubler::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            DOUBLER_NAME,
	            0,
	            DOUBLER_CATEGORY,
	            DOUBLER_VERSION_STR,
	            kVstVersionString,
	            Doubler::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Doubler::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            DOUBLER_NAME "Controller",
	            0,
	            "",
	            DOUBLER_VERSION_STR,
	            kVstVersionString,
	            Doubler::Controller::createInstance)

END_FACTORY
