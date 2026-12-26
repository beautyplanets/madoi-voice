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
BEGIN_FACTORY_DEF (PITCHMONITOR_VENDOR, PITCHMONITOR_URL, PITCHMONITOR_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (PitchMonitor::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            PITCHMONITOR_NAME,
	            0,
	            PITCHMONITOR_CATEGORY,
	            PITCHMONITOR_VERSION_STR,
	            kVstVersionString,
	            PitchMonitor::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (PitchMonitor::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            PITCHMONITOR_NAME "Controller",
	            0,
	            "",
	            PITCHMONITOR_VERSION_STR,
	            kVstVersionString,
	            PitchMonitor::Controller::createInstance)

END_FACTORY
