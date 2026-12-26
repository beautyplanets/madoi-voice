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
BEGIN_FACTORY_DEF (GATE_VENDOR, GATE_URL, GATE_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Gate::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            GATE_NAME,
	            0,
	            GATE_CATEGORY,
	            GATE_VERSION_STR,
	            kVstVersionString,
	            Gate::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Gate::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            GATE_NAME "Controller",
	            0,
	            "",
	            GATE_VERSION_STR,
	            kVstVersionString,
	            Gate::Controller::createInstance)

END_FACTORY
