// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define DEPLOSIVE_NAME          "MadoiDePlosive"
#define DEPLOSIVE_VENDOR        "Madoi Mihoshi"
#define DEPLOSIVE_URL           ""
#define DEPLOSIVE_EMAIL         ""

#define DEPLOSIVE_VERSION_MAJOR 0
#define DEPLOSIVE_VERSION_MINOR 1
#define DEPLOSIVE_VERSION_PATCH 0

#define DEPLOSIVE_STR2(x) #x
#define DEPLOSIVE_STR(x)  DEPLOSIVE_STR2(x)
#define DEPLOSIVE_VERSION_STR                                                         \
	DEPLOSIVE_STR(DEPLOSIVE_VERSION_MAJOR) "." DEPLOSIVE_STR(DEPLOSIVE_VERSION_MINOR) \
	"." DEPLOSIVE_STR(DEPLOSIVE_VERSION_PATCH)
