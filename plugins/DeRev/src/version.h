// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define DEREV_NAME          "MadoiDeRev"
#define DEREV_VENDOR        "Madoi Mihoshi"
#define DEREV_URL           ""
#define DEREV_EMAIL         ""

#define DEREV_VERSION_MAJOR 0
#define DEREV_VERSION_MINOR 1
#define DEREV_VERSION_PATCH 0

#define DEREV_STR2(x) #x
#define DEREV_STR(x)  DEREV_STR2(x)
#define DEREV_VERSION_STR                                                         \
	DEREV_STR(DEREV_VERSION_MAJOR) "." DEREV_STR(DEREV_VERSION_MINOR) \
	"." DEREV_STR(DEREV_VERSION_PATCH)
