// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define DENOISE_NAME          "MadoiDenoise"
#define DENOISE_VENDOR        "Madoi Mihoshi"
#define DENOISE_URL           ""
#define DENOISE_EMAIL         ""

#define DENOISE_VERSION_MAJOR 0
#define DENOISE_VERSION_MINOR 1
#define DENOISE_VERSION_PATCH 0

#define DENOISE_STR2(x) #x
#define DENOISE_STR(x)  DENOISE_STR2(x)
#define DENOISE_VERSION_STR                                                         \
	DENOISE_STR(DENOISE_VERSION_MAJOR) "." DENOISE_STR(DENOISE_VERSION_MINOR) \
	"." DENOISE_STR(DENOISE_VERSION_PATCH)
