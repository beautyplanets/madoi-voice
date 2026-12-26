// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Maximizer {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0xDEE5849A, 0xB37649FF, 0x9FDDC2E1, 0x2E206432);
static const Steinberg::FUID kControllerUID (0xA366324B, 0x1B794863, 0xA582D7E3, 0xE9C43C7E);

#define MAXIMIZER_CATEGORY "Fx|Dynamics"

//------------------------------------------------------------------------------
// パラメータ
//  しきい値を下げた分だけ持ち上げ、天井を超えないように抑える
//  持ち上げ量 = 天井 − しきい値。しきい値を超えた音が抑えられる
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamThreshold = 2, // しきい値(dB)
	kParamCeiling = 3,   // 天井(出力の最大、dB)
	kParamRelease = 4,   // リリース(ms)
};
static constexpr int kNumParams = 5;

static constexpr Madoi::ParamSpec kSpecThreshold {-30.0, 0.0, -6.0, false};
static constexpr Madoi::ParamSpec kSpecCeiling {-12.0, 0.0, -1.0, false};
static constexpr Madoi::ParamSpec kSpecRelease {1.0, 1000.0, 50.0, true};

inline bool isSwitch (Steinberg::Vst::ParamID) { return false; }

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamThreshold: return kSpecThreshold;
		case kParamCeiling: return kSpecCeiling;
		default: return kSpecRelease;
	}
}

// 先読み(ms)。この分だけ音が遅れる(48kHz で 72 サンプル)。口の動きとのずれは感じない程度
static constexpr double kLookaheadMs = 1.5;

// 画面へ渡す値(SharedState::extra)
//  extra[0]: 下げ幅(dB、正)の最大値
//  extra[1]: 入力のピーク(dB、持ち上げる前)+ kLevelOffset の最大値
static constexpr int kExtraReduction = 0;
static constexpr int kExtraLevel = 1;
static constexpr float kLevelOffset = 100.0f;

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜4 の値を double で
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamThreshold;

} // namespace Maximizer
