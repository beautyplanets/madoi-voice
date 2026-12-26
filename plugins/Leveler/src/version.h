// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define LEVELER_NAME          "MadoiLeveler"
#define LEVELER_VENDOR        "Madoi Mihoshi"
#define LEVELER_URL           ""
#define LEVELER_EMAIL         ""

#define LEVELER_VERSION_MAJOR 0
#define LEVELER_VERSION_MINOR 2
#define LEVELER_VERSION_PATCH 0

#define LEVELER_STR2(x) #x
#define LEVELER_STR(x)  LEVELER_STR2(x)
#define LEVELER_VERSION_STR                                                         \
	LEVELER_STR(LEVELER_VERSION_MAJOR) "." LEVELER_STR(LEVELER_VERSION_MINOR) \
	"." LEVELER_STR(LEVELER_VERSION_PATCH)
