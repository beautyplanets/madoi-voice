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
BEGIN_FACTORY_DEF (RETRO_VENDOR, RETRO_URL, RETRO_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Retro::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            RETRO_NAME,
	            0,
	            RETRO_CATEGORY,
	            RETRO_VERSION_STR,
	            kVstVersionString,
	            Retro::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Retro::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            RETRO_NAME "Controller",
	            0,
	            "",
	            RETRO_VERSION_STR,
	            kVstVersionString,
	            Retro::Controller::createInstance)

END_FACTORY
