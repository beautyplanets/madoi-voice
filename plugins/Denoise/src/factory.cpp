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
BEGIN_FACTORY_DEF (DENOISE_VENDOR, DENOISE_URL, DENOISE_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Denoise::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            DENOISE_NAME,
	            0,
	            DENOISE_CATEGORY,
	            DENOISE_VERSION_STR,
	            kVstVersionString,
	            Denoise::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Denoise::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            DENOISE_NAME "Controller",
	            0,
	            "",
	            DENOISE_VERSION_STR,
	            kVstVersionString,
	            Denoise::Controller::createInstance)

END_FACTORY
