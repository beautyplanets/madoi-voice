// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define RESONANCE_NAME          "MadoiResonance"
#define RESONANCE_VENDOR        "Madoi Mihoshi"
#define RESONANCE_URL           ""
#define RESONANCE_EMAIL         ""

#define RESONANCE_VERSION_MAJOR 0
#define RESONANCE_VERSION_MINOR 1
#define RESONANCE_VERSION_PATCH 0

#define RESONANCE_STR2(x) #x
#define RESONANCE_STR(x)  RESONANCE_STR2(x)
#define RESONANCE_VERSION_STR                                                         \
	RESONANCE_STR(RESONANCE_VERSION_MAJOR) "." RESONANCE_STR(RESONANCE_VERSION_MINOR) \
	"." RESONANCE_STR(RESONANCE_VERSION_PATCH)
