// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "plugids.h"

#include <string>
#include <vector>

namespace Leveler {

// プリセット: ID 2〜8 の値(実際の値)
struct Preset
{
	std::wstring name;
	double values[kNumSaved];
};

// 組み込みプリセット
const std::vector<Preset>& builtinPresets ();
// 初期値のプリセット(パラメータの初期値と同じ)
Preset defaultPreset ();

// ユーザープリセット(%APPDATA%\MadoiProject\MadoiLeveler\Presets\*.mlev)
std::wstring userPresetDir (bool create);
std::vector<std::wstring> listUserPresets (); // フルパス
bool savePresetFile (const std::wstring& path, const Preset& p);
bool loadPresetFile (const std::wstring& path, Preset& p);

} // namespace Leveler
