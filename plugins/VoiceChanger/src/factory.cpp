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
BEGIN_FACTORY_DEF (VOICECHANGER_VENDOR, VOICECHANGER_URL, VOICECHANGER_EMAIL)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (VoiceChanger::kProcessorUID),
	            PClassInfo::kManyInstances,
	            kVstAudioEffectClass,
	            VOICECHANGER_NAME,
	            0,
	            VOICECHANGER_CATEGORY,
	            VOICECHANGER_VERSION_STR,
	            kVstVersionString,
	            VoiceChanger::Processor::createInstance)

	DEF_CLASS2 (INLINE_UID_FROM_FUID (VoiceChanger::kControllerUID),
	            PClassInfo::kManyInstances,
	            kVstComponentControllerClass,
	            VOICECHANGER_NAME "Controller",
	            0,
	            "",
	            VOICECHANGER_VERSION_STR,
	            kVstVersionString,
	            VoiceChanger::Controller::createInstance)

END_FACTORY
