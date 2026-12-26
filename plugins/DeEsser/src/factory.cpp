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
BEGIN_FACTORY_DEF (DEESSER_VENDOR, DEESSER_URL, DEESSER_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (DeEsser::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            DEESSER_NAME,
	            0,
	            DEESSER_CATEGORY,
	            DEESSER_VERSION_STR,
	            kVstVersionString,
	            DeEsser::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (DeEsser::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            DEESSER_NAME "Controller",
	            0,
	            "",
	            DEESSER_VERSION_STR,
	            kVstVersionString,
	            DeEsser::Controller::createInstance)

END_FACTORY
