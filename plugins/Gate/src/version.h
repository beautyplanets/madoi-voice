// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define GATE_NAME          "MadoiGate"
#define GATE_VENDOR        "Madoi Mihoshi"
#define GATE_URL           ""
#define GATE_EMAIL         ""

#define GATE_VERSION_MAJOR 0
#define GATE_VERSION_MINOR 1
#define GATE_VERSION_PATCH 2

#define GATE_STR2(x) #x
#define GATE_STR(x)  GATE_STR2(x)
#define GATE_VERSION_STR                                                \
	GATE_STR(GATE_VERSION_MAJOR) "." GATE_STR(GATE_VERSION_MINOR) \
	"." GATE_STR(GATE_VERSION_PATCH)
