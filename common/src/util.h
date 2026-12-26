// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include <windows.h>
#include <cstddef>
#include <string>

namespace Madoi {

// このプラグイン DLL のモジュールハンドル
HINSTANCE moduleInstance ();

// 表示用: "440 Hz" / "1.23 kHz" / "12.3 kHz"
void formatFreq (wchar_t* buf, size_t size, double hz);
// 平均律(A4 = 440Hz)での音名とセント。longCents なら "B5   +31 cents"、それ以外は "B5 +31¢"
void formatNote (wchar_t* buf, size_t size, double hz, bool longCents);

// 周波数の入力を読む。"1000" / "1k" / "1.5kHz" / 音名 "A4" "C#3" "Bb2" を受け付ける
bool parseFrequency (const wchar_t* text, double minHz, double maxHz, double& hz);
// 数値(dB など)の入力を読み、[minV, maxV] に収める
bool parseNumber (const wchar_t* text, double minV, double maxV, double& v);

// 改名したプラグイン用: newDir がまだ無いときだけ、oldDir のファイル(pattern に合うもの)を newDir へ写す。
// 元のファイルは残す。newDir が一度できたら何もしない(消したプリセットが戻ってこないように)
void copyFilesFromOldFolder (const std::wstring& oldDir, const std::wstring& newDir, const wchar_t* pattern);

// 出力ゲイン(全プラグイン共通: -24〜+24dB。パラメータの正規化値 0〜1 と直線で対応)
static constexpr double kGainMinDb = -24.0;
static constexpr double kGainMaxDb = 24.0;
inline double gainDbToNormalized (double db)
{
	const double v = (db - kGainMinDb) / (kGainMaxDb - kGainMinDb);
	return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v);
}
inline double normalizedToGainDb (double v)
{
	return kGainMinDb + (kGainMaxDb - kGainMinDb) * v;
}

} // namespace Madoi
