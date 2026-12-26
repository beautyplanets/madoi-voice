// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define BREATH_NAME          "MadoiBreath"
#define BREATH_VENDOR        "Madoi Mihoshi"
#define BREATH_URL           ""
#define BREATH_EMAIL         ""

#define BREATH_VERSION_MAJOR 0
#define BREATH_VERSION_MINOR 1
#define BREATH_VERSION_PATCH 0

#define BREATH_STR2(x) #x
#define BREATH_STR(x)  BREATH_STR2(x)
#define BREATH_VERSION_STR                                                         \
	BREATH_STR(BREATH_VERSION_MAJOR) "." BREATH_STR(BREATH_VERSION_MINOR) \
	"." BREATH_STR(BREATH_VERSION_PATCH)
