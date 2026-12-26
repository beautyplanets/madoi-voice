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
BEGIN_FACTORY_DEF (LEVELER_VENDOR, LEVELER_URL, LEVELER_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Leveler::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            LEVELER_NAME,
	            0,
	            LEVELER_CATEGORY,
	            LEVELER_VERSION_STR,
	            kVstVersionString,
	            Leveler::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Leveler::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            LEVELER_NAME "Controller",
	            0,
	            "",
	            LEVELER_VERSION_STR,
	            kVstVersionString,
	            Leveler::Controller::createInstance)

END_FACTORY
