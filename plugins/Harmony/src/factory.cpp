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
BEGIN_FACTORY_DEF (HARMONY_VENDOR, HARMONY_URL, HARMONY_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Harmony::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            HARMONY_NAME,
	            0,
	            HARMONY_CATEGORY,
	            HARMONY_VERSION_STR,
	            kVstVersionString,
	            Harmony::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Harmony::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            HARMONY_NAME "Controller",
	            0,
	            "",
	            HARMONY_VERSION_STR,
	            kVstVersionString,
	            Harmony::Controller::createInstance)

END_FACTORY
