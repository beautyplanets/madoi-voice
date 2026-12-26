// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define CHORUS_NAME          "MadoiChorus"
#define CHORUS_VENDOR        "Madoi Mihoshi"
#define CHORUS_URL           ""
#define CHORUS_EMAIL         ""

#define CHORUS_VERSION_MAJOR 0
#define CHORUS_VERSION_MINOR 1
#define CHORUS_VERSION_PATCH 0

#define CHORUS_STR2(x) #x
#define CHORUS_STR(x)  CHORUS_STR2(x)
#define CHORUS_VERSION_STR                                                         \
	CHORUS_STR(CHORUS_VERSION_MAJOR) "." CHORUS_STR(CHORUS_VERSION_MINOR) \
	"." CHORUS_STR(CHORUS_VERSION_PATCH)
