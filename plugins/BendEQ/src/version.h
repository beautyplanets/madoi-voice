// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#define BENDEQ_NAME          "MadoiBendEQ"
#define BENDEQ_VENDOR        "Madoi Mihoshi"
#define BENDEQ_URL           ""
#define BENDEQ_EMAIL         ""

#define BENDEQ_VERSION_MAJOR 0
#define BENDEQ_VERSION_MINOR 1
#define BENDEQ_VERSION_PATCH 1

#define BENDEQ_STR2(x) #x
#define BENDEQ_STR(x)  BENDEQ_STR2(x)
#define BENDEQ_VERSION_STR                                                  \
	BENDEQ_STR(BENDEQ_VERSION_MAJOR) "." BENDEQ_STR(BENDEQ_VERSION_MINOR) \
	"." BENDEQ_STR(BENDEQ_VERSION_PATCH)
