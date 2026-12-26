// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define HARMONY_NAME          "MadoiHarmony"
#define HARMONY_VENDOR        "Madoi Mihoshi"
#define HARMONY_URL           ""
#define HARMONY_EMAIL         ""

#define HARMONY_VERSION_MAJOR 0
#define HARMONY_VERSION_MINOR 1
#define HARMONY_VERSION_PATCH 0

#define HARMONY_STR2(x) #x
#define HARMONY_STR(x)  HARMONY_STR2(x)
#define HARMONY_VERSION_STR                                                         \
	HARMONY_STR(HARMONY_VERSION_MAJOR) "." HARMONY_STR(HARMONY_VERSION_MINOR) \
	"." HARMONY_STR(HARMONY_VERSION_PATCH)
