// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define MOUTHCLICK_NAME          "MadoiMouthClick"
#define MOUTHCLICK_VENDOR        "Madoi Mihoshi"
#define MOUTHCLICK_URL           ""
#define MOUTHCLICK_EMAIL         ""

#define MOUTHCLICK_VERSION_MAJOR 0
#define MOUTHCLICK_VERSION_MINOR 1
#define MOUTHCLICK_VERSION_PATCH 0

#define MOUTHCLICK_STR2(x) #x
#define MOUTHCLICK_STR(x)  MOUTHCLICK_STR2(x)
#define MOUTHCLICK_VERSION_STR                                                         \
	MOUTHCLICK_STR(MOUTHCLICK_VERSION_MAJOR) "." MOUTHCLICK_STR(MOUTHCLICK_VERSION_MINOR) \
	"." MOUTHCLICK_STR(MOUTHCLICK_VERSION_PATCH)
