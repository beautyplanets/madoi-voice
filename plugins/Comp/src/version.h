// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define COMP_NAME          "MadoiComp"
#define COMP_VENDOR        "Madoi Mihoshi"
#define COMP_URL           ""
#define COMP_EMAIL         ""

#define COMP_VERSION_MAJOR 0
#define COMP_VERSION_MINOR 1
#define COMP_VERSION_PATCH 1

#define COMP_STR2(x) #x
#define COMP_STR(x)  COMP_STR2(x)
#define COMP_VERSION_STR                                                \
	COMP_STR(COMP_VERSION_MAJOR) "." COMP_STR(COMP_VERSION_MINOR) \
	"." COMP_STR(COMP_VERSION_PATCH)
