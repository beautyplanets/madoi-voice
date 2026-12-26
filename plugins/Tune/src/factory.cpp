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
BEGIN_FACTORY_DEF (TUNE_VENDOR, TUNE_URL, TUNE_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Tune::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            TUNE_NAME,
	            0,
	            TUNE_CATEGORY,
	            TUNE_VERSION_STR,
	            kVstVersionString,
	            Tune::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Tune::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            TUNE_NAME "Controller",
	            0,
	            "",
	            TUNE_VERSION_STR,
	            kVstVersionString,
	            Tune::Controller::createInstance)

END_FACTORY
