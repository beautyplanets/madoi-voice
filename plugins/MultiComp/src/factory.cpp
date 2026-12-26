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
BEGIN_FACTORY_DEF (MULTICOMP_VENDOR, MULTICOMP_URL, MULTICOMP_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (MultiComp::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            MULTICOMP_NAME,
	            0,
	            MULTICOMP_CATEGORY,
	            MULTICOMP_VERSION_STR,
	            kVstVersionString,
	            MultiComp::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (MultiComp::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            MULTICOMP_NAME "Controller",
	            0,
	            "",
	            MULTICOMP_VERSION_STR,
	            kVstVersionString,
	            MultiComp::Controller::createInstance)

END_FACTORY
