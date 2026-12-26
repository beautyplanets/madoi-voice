// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define SHIFT_NAME          "MadoiShift"
#define SHIFT_VENDOR        "Madoi Mihoshi"
#define SHIFT_URL           ""
#define SHIFT_EMAIL         ""

#define SHIFT_VERSION_MAJOR 0
#define SHIFT_VERSION_MINOR 1
#define SHIFT_VERSION_PATCH 0

#define SHIFT_STR2(x) #x
#define SHIFT_STR(x)  SHIFT_STR2(x)
#define SHIFT_VERSION_STR                                                         \
	SHIFT_STR(SHIFT_VERSION_MAJOR) "." SHIFT_STR(SHIFT_VERSION_MINOR) \
	"." SHIFT_STR(SHIFT_VERSION_PATCH)
