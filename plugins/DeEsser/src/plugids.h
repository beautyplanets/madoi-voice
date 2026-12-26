// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace DeEsser {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0x720E00EE, 0x00314FC9, 0x88F64F41, 0x6036C310);
static const Steinberg::FUID kControllerUID (0x80747649, 0xF8F04ED8, 0xA83FE0EE, 0x6EE7EEA4);

#define DEESSER_CATEGORY "Fx|Dynamics"

enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamFreq = 2,      // 検出・抑制する帯域の中心(ベル)/ 下限(ハイ)
	kParamWidth = 3,     // ベルの幅(オクターブ)
	kParamThreshold = 4, // しきい値(dB)。絶対: 帯域のレベル(dBFS)、相対: 帯域 − 全帯域
	kParamRange = 5,     // 最大の下げ幅(dB)
	kParamRelease = 6,   // 戻りの速さ(ms)
	kParamShape = 7,     // 帯域の形: ベル / ハイ
	kParamMode = 8,      // 下げ方: 帯域だけ / 全体
	kParamDetect = 9,    // 検出: 絶対 / 相対
	kParamListen = 10,   // 試聴: オフ / 削った音 / 検出帯域
};

// 連続値の範囲と初期値
static constexpr Madoi::ParamSpec kSpecFreq {2000.0, 16000.0, 6500.0, true};
static constexpr Madoi::ParamSpec kSpecWidth {0.3, 3.0, 1.5, false};
static constexpr Madoi::ParamSpec kSpecThreshold {-60.0, 0.0, -15.0, false};
static constexpr Madoi::ParamSpec kSpecRange {0.0, 24.0, 12.0, false};
static constexpr Madoi::ParamSpec kSpecRelease {10.0, 250.0, 60.0, true};

enum Shape { kShapeBell = 0, kShapeHigh = 1, kShapeCount };
enum Mode { kModeSplit = 0, kModeWide = 1, kModeCount };
enum Detect { kDetectAbsolute = 0, kDetectRelative = 1, kDetectCount };
enum Listen { kListenOff = 0, kListenRemoved = 1, kListenSidechain = 2, kListenCount };

static constexpr int kDefShape = kShapeBell;
static constexpr int kDefMode = kModeSplit;
static constexpr int kDefDetect = kDetectRelative;
static constexpr int kDefListen = kListenOff;

// 表示用の共有値(SharedState::extra)
//  extra[0]: 下げ幅(dB, 正の値)の最大値
//  extra[1]: 検出レベル(dB)+ kLevelOffset の最大値
static constexpr int kExtraReduction = 0;
static constexpr int kExtraLevel = 1;
static constexpr float kLevelOffset = 100.0f;

// 保存する順番(版 1)
static constexpr Steinberg::Vst::ParamID kDoubleParams[] = {kParamFreq, kParamWidth, kParamThreshold, kParamRange,
                                                            kParamRelease};
static constexpr Steinberg::Vst::ParamID kIntParams[] = {kParamShape, kParamMode, kParamDetect, kParamListen};
static constexpr int kNumParams = 11;

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamFreq: return kSpecFreq;
		case kParamWidth: return kSpecWidth;
		case kParamThreshold: return kSpecThreshold;
		case kParamRange: return kSpecRange;
		default: return kSpecRelease;
	}
}

inline int countOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamShape: return kShapeCount;
		case kParamMode: return kModeCount;
		case kParamDetect: return kDetectCount;
		default: return kListenCount;
	}
}

// 保存データの版数
//  1: int8 bypass, double 出力ゲイン, double 周波数, 幅, しきい値, 最大量, 戻り,
//     int32 形, 方式, 検出, 試聴
static constexpr Steinberg::int32 kStateVersion = 1;

} // namespace DeEsser
