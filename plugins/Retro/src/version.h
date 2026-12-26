// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define RETRO_NAME          "MadoiRetro"
#define RETRO_VENDOR        "Madoi Mihoshi"
#define RETRO_URL           ""
#define RETRO_EMAIL         ""

#define RETRO_VERSION_MAJOR 0
#define RETRO_VERSION_MINOR 1
#define RETRO_VERSION_PATCH 3

#define RETRO_STR2(x) #x
#define RETRO_STR(x)  RETRO_STR2(x)
#define RETRO_VERSION_STR                                                \
	RETRO_STR(RETRO_VERSION_MAJOR) "." RETRO_STR(RETRO_VERSION_MINOR) \
	"." RETRO_STR(RETRO_VERSION_PATCH)
