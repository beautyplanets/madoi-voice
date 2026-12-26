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
BEGIN_FACTORY_DEF (SATURATOR_VENDOR, SATURATOR_URL, SATURATOR_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Saturator::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            SATURATOR_NAME,
	            0,
	            SATURATOR_CATEGORY,
	            SATURATOR_VERSION_STR,
	            kVstVersionString,
	            Saturator::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Saturator::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            SATURATOR_NAME "Controller",
	            0,
	            "",
	            SATURATOR_VERSION_STR,
	            kVstVersionString,
	            Saturator::Controller::createInstance)

END_FACTORY
