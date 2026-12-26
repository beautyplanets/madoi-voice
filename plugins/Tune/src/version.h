// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define TUNE_NAME          "MadoiTune"
#define TUNE_VENDOR        "Madoi Mihoshi"
#define TUNE_URL           ""
#define TUNE_EMAIL         ""

#define TUNE_VERSION_MAJOR 0
#define TUNE_VERSION_MINOR 1
#define TUNE_VERSION_PATCH 0

#define TUNE_STR2(x) #x
#define TUNE_STR(x)  TUNE_STR2(x)
#define TUNE_VERSION_STR                                                         \
	TUNE_STR(TUNE_VERSION_MAJOR) "." TUNE_STR(TUNE_VERSION_MINOR) \
	"." TUNE_STR(TUNE_VERSION_PATCH)
