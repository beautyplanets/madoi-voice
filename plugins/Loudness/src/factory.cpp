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
BEGIN_FACTORY_DEF (LOUDNESS_VENDOR, LOUDNESS_URL, LOUDNESS_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Loudness::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            LOUDNESS_NAME,
	            0,
	            LOUDNESS_CATEGORY,
	            LOUDNESS_VERSION_STR,
	            kVstVersionString,
	            Loudness::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Loudness::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            LOUDNESS_NAME "Controller",
	            0,
	            "",
	            LOUDNESS_VERSION_STR,
	            kVstVersionString,
	            Loudness::Controller::createInstance)

END_FACTORY
