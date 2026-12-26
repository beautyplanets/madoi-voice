// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define DOUBLER_NAME          "MadoiDoubler"
#define DOUBLER_VENDOR        "Madoi Mihoshi"
#define DOUBLER_URL           ""
#define DOUBLER_EMAIL         ""

#define DOUBLER_VERSION_MAJOR 0
#define DOUBLER_VERSION_MINOR 1
#define DOUBLER_VERSION_PATCH 0

#define DOUBLER_STR2(x) #x
#define DOUBLER_STR(x)  DOUBLER_STR2(x)
#define DOUBLER_VERSION_STR                                                         \
	DOUBLER_STR(DOUBLER_VERSION_MAJOR) "." DOUBLER_STR(DOUBLER_VERSION_MINOR) \
	"." DOUBLER_STR(DOUBLER_VERSION_PATCH)
