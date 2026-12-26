// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define DEESSER_NAME          "MadoiDeEsser"
#define DEESSER_VENDOR        "Madoi Mihoshi"
#define DEESSER_URL           ""
#define DEESSER_EMAIL         ""

#define DEESSER_VERSION_MAJOR 0
#define DEESSER_VERSION_MINOR 1
#define DEESSER_VERSION_PATCH 1

#define DEESSER_STR2(x) #x
#define DEESSER_STR(x)  DEESSER_STR2(x)
#define DEESSER_VERSION_STR                                                      \
	DEESSER_STR(DEESSER_VERSION_MAJOR) "." DEESSER_STR(DEESSER_VERSION_MINOR) \
	"." DEESSER_STR(DEESSER_VERSION_PATCH)
