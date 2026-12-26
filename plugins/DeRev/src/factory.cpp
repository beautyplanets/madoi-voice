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
BEGIN_FACTORY_DEF (DEREV_VENDOR, DEREV_URL, DEREV_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (DeRev::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            DEREV_NAME,
	            0,
	            DEREV_CATEGORY,
	            DEREV_VERSION_STR,
	            kVstVersionString,
	            DeRev::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (DeRev::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            DEREV_NAME "Controller",
	            0,
	            "",
	            DEREV_VERSION_STR,
	            kVstVersionString,
	            DeRev::Controller::createInstance)

END_FACTORY
