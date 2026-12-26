// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define EXCITER_NAME          "MadoiExciter"
#define EXCITER_VENDOR        "Madoi Mihoshi"
#define EXCITER_URL           ""
#define EXCITER_EMAIL         ""

#define EXCITER_VERSION_MAJOR 0
#define EXCITER_VERSION_MINOR 1
#define EXCITER_VERSION_PATCH 0

#define EXCITER_STR2(x) #x
#define EXCITER_STR(x)  EXCITER_STR2(x)
#define EXCITER_VERSION_STR                                                         \
	EXCITER_STR(EXCITER_VERSION_MAJOR) "." EXCITER_STR(EXCITER_VERSION_MINOR) \
	"." EXCITER_STR(EXCITER_VERSION_PATCH)
