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
BEGIN_FACTORY_DEF (EXCITER_VENDOR, EXCITER_URL, EXCITER_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Exciter::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            EXCITER_NAME,
	            0,
	            EXCITER_CATEGORY,
	            EXCITER_VERSION_STR,
	            kVstVersionString,
	            Exciter::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Exciter::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            EXCITER_NAME "Controller",
	            0,
	            "",
	            EXCITER_VERSION_STR,
	            kVstVersionString,
	            Exciter::Controller::createInstance)

END_FACTORY
