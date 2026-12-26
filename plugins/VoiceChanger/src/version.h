// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define VOICECHANGER_NAME          "MadoiVoiceChanger"
#define VOICECHANGER_VENDOR        "Madoi Mihoshi"
#define VOICECHANGER_URL           ""
#define VOICECHANGER_EMAIL         ""

#define VOICECHANGER_VERSION_MAJOR 0
#define VOICECHANGER_VERSION_MINOR 1
#define VOICECHANGER_VERSION_PATCH 1

#define VOICECHANGER_STR2(x) #x
#define VOICECHANGER_STR(x)  VOICECHANGER_STR2(x)
#define VOICECHANGER_VERSION_STR                                                              \
	VOICECHANGER_STR(VOICECHANGER_VERSION_MAJOR) "." VOICECHANGER_STR(VOICECHANGER_VERSION_MINOR) \
	"." VOICECHANGER_STR(VOICECHANGER_VERSION_PATCH)
