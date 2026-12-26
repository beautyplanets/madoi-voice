// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define REVERB_NAME          "MadoiReverb"
#define REVERB_VENDOR        "Madoi Mihoshi"
#define REVERB_URL           ""
#define REVERB_EMAIL         ""

#define REVERB_VERSION_MAJOR 0
#define REVERB_VERSION_MINOR 1
#define REVERB_VERSION_PATCH 1

#define REVERB_STR2(x) #x
#define REVERB_STR(x)  REVERB_STR2(x)
#define REVERB_VERSION_STR                                                      \
	REVERB_STR(REVERB_VERSION_MAJOR) "." REVERB_STR(REVERB_VERSION_MINOR) \
	"." REVERB_STR(REVERB_VERSION_PATCH)
