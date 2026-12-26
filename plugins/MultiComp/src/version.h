// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define MULTICOMP_NAME          "MadoiMultiComp"
#define MULTICOMP_VENDOR        "Madoi Mihoshi"
#define MULTICOMP_URL           ""
#define MULTICOMP_EMAIL         ""

#define MULTICOMP_VERSION_MAJOR 0
#define MULTICOMP_VERSION_MINOR 1
#define MULTICOMP_VERSION_PATCH 1

#define MULTICOMP_STR2(x) #x
#define MULTICOMP_STR(x)  MULTICOMP_STR2(x)
#define MULTICOMP_VERSION_STR                                                \
	MULTICOMP_STR(MULTICOMP_VERSION_MAJOR) "." MULTICOMP_STR(MULTICOMP_VERSION_MINOR) \
	"." MULTICOMP_STR(MULTICOMP_VERSION_PATCH)
