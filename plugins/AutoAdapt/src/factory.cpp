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
BEGIN_FACTORY_DEF (AUTOADAPT_VENDOR, AUTOADAPT_URL, AUTOADAPT_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (AutoAdapt::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            AUTOADAPT_NAME,
	            0,
	            AUTOADAPT_CATEGORY,
	            AUTOADAPT_VERSION_STR,
	            kVstVersionString,
	            AutoAdapt::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (AutoAdapt::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            AUTOADAPT_NAME "Controller",
	            0,
	            "",
	            AUTOADAPT_VERSION_STR,
	            kVstVersionString,
	            AutoAdapt::Controller::createInstance)

END_FACTORY
