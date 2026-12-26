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
BEGIN_FACTORY_DEF (MAXIMIZER_VENDOR, MAXIMIZER_URL, MAXIMIZER_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Maximizer::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            MAXIMIZER_NAME,
	            0,
	            MAXIMIZER_CATEGORY,
	            MAXIMIZER_VERSION_STR,
	            kVstVersionString,
	            Maximizer::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (Maximizer::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            MAXIMIZER_NAME "Controller",
	            0,
	            "",
	            MAXIMIZER_VERSION_STR,
	            kVstVersionString,
	            Maximizer::Controller::createInstance)

END_FACTORY
