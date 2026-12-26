// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
// MadoiRender stress: 長時間の使用に代わる自動テスト
#pragma once

#include "renderhost.h"

#include <cstdint>
#include <string>
#include <vector>

namespace MadoiRender {

struct StressResult
{
	std::vector<std::wstring> problems; // 空なら合格
	std::wstring summary;
};

// minutes: 音の長さ(分)。withEditor: 処理している間、画面を開け閉めする
StressResult runStress (RenderPlugin& pl, double minutes, uint32_t seed, bool withEditor);

} // namespace MadoiRender
