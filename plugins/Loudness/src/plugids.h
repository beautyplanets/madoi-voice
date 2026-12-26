// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Loudness {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0xE13262CA, 0xEE484F5C, 0xBA16B5EE, 0xD5374B5D);
static const Steinberg::FUID kControllerUID (0x7896FCF9, 0x8CBB4D0A, 0xAB1C0958, 0x7DE63C05);

#define LOUDNESS_CATEGORY "Fx|Analyzer"

//------------------------------------------------------------------------------
// パラメータ
//  ラウドネスメーター(ITU-R BS.1770-4 / EBU R128)。音は変えない(出力ゲインだけかかる)
//  測るのは出力ゲインをかけた後の音
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,     // 使わない(他のプラグインとそろえるため)
	kParamOutputGain = 1,
	kParamTarget = 2,     // 目標(LUFS)
	kParamReset = 3,      // 値が変わったら、統合値・LRA・トゥルーピークの最大をリセット
};
static constexpr int kNumParams = 4;

static constexpr Madoi::ParamSpec kSpecTarget {-30.0, -8.0, -14.0, false};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

inline bool isSwitch (Steinberg::Vst::ParamID id) { return id == kParamReset; }
inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id) { return id == kParamTarget ? kSpecTarget : kSpecSwitch; }

// 画面へ渡す値(SharedState::extra)。LUFS / dBTP は + kOffset して正の値で渡す
static constexpr int kExtraMomentary = 0; // 瞬時(400ms)
static constexpr int kExtraShortTerm = 1; // 短期(3s)
static constexpr int kExtraIntegrated = 2; // 統合(リセットから)
static constexpr int kExtraLra = 3;       // ラウドネスレンジ(LU、オフセットなし)
static constexpr int kExtraTruePeakMax = 4; // トゥルーピークの最大(リセットから)
static constexpr int kExtraTruePeak = 5;  // このブロックのトゥルーピーク
static constexpr int kExtraSeconds = 6;   // 統合を始めてからの秒数(オフセットなし)
static constexpr float kOffset = 200.0f;
static constexpr double kFloorLufs = -70.0;

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, double 目標, double リセット
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamTarget;

} // namespace Loudness
