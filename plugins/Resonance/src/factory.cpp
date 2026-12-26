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
BEGIN_FACTORY_DEF (RESONANCE_VENDOR, RESONANCE_URL, RESONANCE_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Resonance::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            RESONANCE_NAME,
	            0,
	            RESONANCE_CATEGORY,
	            RESONANCE_VERSION_STR,
	            kVstVersionString,
	            Resonance::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Resonance::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            RESONANCE_NAME "Controller",
	            0,
	            "",
	            RESONANCE_VERSION_STR,
	            kVstVersionString,
	            Resonance::Controller::createInstance)

END_FACTORY
