// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define AUTOADAPT_NAME          "MadoiAutoAdapt"
#define AUTOADAPT_VENDOR        "Madoi Mihoshi"
#define AUTOADAPT_URL           ""
#define AUTOADAPT_EMAIL         ""

#define AUTOADAPT_VERSION_MAJOR 0
#define AUTOADAPT_VERSION_MINOR 1
#define AUTOADAPT_VERSION_PATCH 0

#define AUTOADAPT_STR2(x) #x
#define AUTOADAPT_STR(x)  AUTOADAPT_STR2(x)
#define AUTOADAPT_VERSION_STR                                                         \
	AUTOADAPT_STR(AUTOADAPT_VERSION_MAJOR) "." AUTOADAPT_STR(AUTOADAPT_VERSION_MINOR) \
	"." AUTOADAPT_STR(AUTOADAPT_VERSION_PATCH)
