// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "curve.h"

#include <string>
#include <vector>

namespace BendEQ {

struct Preset
{
	std::wstring name;
	Curve curve;
};

// 組み込みのプリセット(ボーカル用など)
const std::vector<Preset>& builtinPresets ();

//------------------------------------------------------------------------------
// ユーザーのプリセット
//  場所: %APPDATA%\MadoiProject\MadoiBendEQ\Presets\*.speq
//  形式: UTF-8 のテキスト。1 行に 1 つ。# で始まる行はコメント
//    point <Hz> <dB>                         自由な点(20Hz と 20kHz の点は必ず含める)
//    band <種類> <Hz> <dB> <Q> <dB/oct>      種類: peak / lowshelf / highshelf / highpass / lowpass
//------------------------------------------------------------------------------
std::wstring presetFolder (); // 無ければ作る
std::vector<std::wstring> listUserPresets (); // フルパス(名前順)
std::wstring presetDisplayName (const std::wstring& path); // ファイル名から拡張子を除いたもの
bool savePresetFile (const std::wstring& path, const Curve& curve);
bool loadPresetFile (const std::wstring& path, Curve& curve);

// テキストとの変換(ファイルを介さない部分。テスト用にも使う)
std::string presetToText (const Curve& curve);
bool presetFromText (const std::string& text, Curve& curve);

} // namespace BendEQ
