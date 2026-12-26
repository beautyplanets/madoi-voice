// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define MAXIMIZER_NAME          "MadoiMaximizer"
#define MAXIMIZER_VENDOR        "Madoi Mihoshi"
#define MAXIMIZER_URL           ""
#define MAXIMIZER_EMAIL         ""

#define MAXIMIZER_VERSION_MAJOR 0
#define MAXIMIZER_VERSION_MINOR 1
#define MAXIMIZER_VERSION_PATCH 1

#define MAXIMIZER_STR2(x) #x
#define MAXIMIZER_STR(x)  MAXIMIZER_STR2(x)
#define MAXIMIZER_VERSION_STR                                                \
	MAXIMIZER_STR(MAXIMIZER_VERSION_MAJOR) "." MAXIMIZER_STR(MAXIMIZER_VERSION_MINOR) \
	"." MAXIMIZER_STR(MAXIMIZER_VERSION_PATCH)
