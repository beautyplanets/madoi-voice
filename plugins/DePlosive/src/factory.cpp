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
BEGIN_FACTORY_DEF (DEPLOSIVE_VENDOR, DEPLOSIVE_URL, DEPLOSIVE_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (DePlosive::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            DEPLOSIVE_NAME,
	            0,
	            DEPLOSIVE_CATEGORY,
	            DEPLOSIVE_VERSION_STR,
	            kVstVersionString,
	            DePlosive::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (DePlosive::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            DEPLOSIVE_NAME "Controller",
	            0,
	            "",
	            DEPLOSIVE_VERSION_STR,
	            kVstVersionString,
	            DePlosive::Controller::createInstance)

END_FACTORY
