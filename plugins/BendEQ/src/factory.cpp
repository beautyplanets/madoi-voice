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
BEGIN_FACTORY_DEF (BENDEQ_VENDOR, BENDEQ_URL, BENDEQ_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (BendEQ::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            BENDEQ_NAME,
	            0,
	            BENDEQ_CATEGORY,
	            BENDEQ_VERSION_STR,
	            kVstVersionString,
	            BendEQ::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (BendEQ::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            BENDEQ_NAME "Controller",
	            0,
	            "",
	            BENDEQ_VERSION_STR,
	            kVstVersionString,
	            BendEQ::Controller::createInstance)

END_FACTORY
