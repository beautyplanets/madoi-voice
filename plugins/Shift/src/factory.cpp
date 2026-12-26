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
BEGIN_FACTORY_DEF (SHIFT_VENDOR, SHIFT_URL, SHIFT_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Shift::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            SHIFT_NAME,
	            0,
	            SHIFT_CATEGORY,
	            SHIFT_VERSION_STR,
	            kVstVersionString,
	            Shift::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Shift::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            SHIFT_NAME "Controller",
	            0,
	            "",
	            SHIFT_VERSION_STR,
	            kVstVersionString,
	            Shift::Controller::createInstance)

END_FACTORY
