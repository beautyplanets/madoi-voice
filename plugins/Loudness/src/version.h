// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define LOUDNESS_NAME          "MadoiLoudness"
#define LOUDNESS_VENDOR        "Madoi Mihoshi"
#define LOUDNESS_URL           ""
#define LOUDNESS_EMAIL         ""

#define LOUDNESS_VERSION_MAJOR 0
#define LOUDNESS_VERSION_MINOR 1
#define LOUDNESS_VERSION_PATCH 1

#define LOUDNESS_STR2(x) #x
#define LOUDNESS_STR(x)  LOUDNESS_STR2(x)
#define LOUDNESS_VERSION_STR                                                \
	LOUDNESS_STR(LOUDNESS_VERSION_MAJOR) "." LOUDNESS_STR(LOUDNESS_VERSION_MINOR) \
	"." LOUDNESS_STR(LOUDNESS_VERSION_PATCH)
