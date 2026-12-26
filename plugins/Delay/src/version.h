// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define DELAY_NAME          "MadoiDelay"
#define DELAY_VENDOR        "Madoi Mihoshi"
#define DELAY_URL           ""
#define DELAY_EMAIL         ""

#define DELAY_VERSION_MAJOR 0
#define DELAY_VERSION_MINOR 1
#define DELAY_VERSION_PATCH 0

#define DELAY_STR2(x) #x
#define DELAY_STR(x)  DELAY_STR2(x)
#define DELAY_VERSION_STR                                                         \
	DELAY_STR(DELAY_VERSION_MAJOR) "." DELAY_STR(DELAY_VERSION_MINOR) \
	"." DELAY_STR(DELAY_VERSION_PATCH)
