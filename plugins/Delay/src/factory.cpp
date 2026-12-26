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
BEGIN_FACTORY_DEF (DELAY_VENDOR, DELAY_URL, DELAY_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Delay::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            DELAY_NAME,
	            0,
	            DELAY_CATEGORY,
	            DELAY_VERSION_STR,
	            kVstVersionString,
	            Delay::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Delay::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            DELAY_NAME "Controller",
	            0,
	            "",
	            DELAY_VERSION_STR,
	            kVstVersionString,
	            Delay::Controller::createInstance)

END_FACTORY
