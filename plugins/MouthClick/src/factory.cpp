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
BEGIN_FACTORY_DEF (MOUTHCLICK_VENDOR, MOUTHCLICK_URL, MOUTHCLICK_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (MouthClick::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            MOUTHCLICK_NAME,
	            0,
	            MOUTHCLICK_CATEGORY,
	            MOUTHCLICK_VERSION_STR,
	            kVstVersionString,
	            MouthClick::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (MouthClick::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            MOUTHCLICK_NAME "Controller",
	            0,
	            "",
	            MOUTHCLICK_VERSION_STR,
	            kVstVersionString,
	            MouthClick::Controller::createInstance)

END_FACTORY
