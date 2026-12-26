// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define SATURATOR_NAME          "MadoiSaturator"
#define SATURATOR_VENDOR        "Madoi Mihoshi"
#define SATURATOR_URL           ""
#define SATURATOR_EMAIL         ""

#define SATURATOR_VERSION_MAJOR 0
#define SATURATOR_VERSION_MINOR 1
#define SATURATOR_VERSION_PATCH 0

#define SATURATOR_STR2(x) #x
#define SATURATOR_STR(x)  SATURATOR_STR2(x)
#define SATURATOR_VERSION_STR                                                         \
	SATURATOR_STR(SATURATOR_VERSION_MAJOR) "." SATURATOR_STR(SATURATOR_VERSION_MINOR) \
	"." SATURATOR_STR(SATURATOR_VERSION_PATCH)
