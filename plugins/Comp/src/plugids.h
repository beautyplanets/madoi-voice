// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Comp {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0xB91ACAA8, 0xA3DF4E6A, 0x84EF08A6, 0x88E3B871);
static const Steinberg::FUID kControllerUID (0x9193E11A, 0xCB114102, 0x8CF4648D, 0xFDCCD3D0);

#define COMP_CATEGORY "Fx|Dynamics"

//------------------------------------------------------------------------------
// パラメータ
//  一般的なコンプ(遅延なし)。L/R は同じだけ下げる(定位が動かない)。
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamThreshold = 2, // しきい値(dB)
	kParamRatio = 3,     // 比率(n:1)
	kParamKnee = 4,      // ニーの幅(dB)
	kParamAttack = 5,    // アタック(ms)
	kParamRelease = 6,   // リリース(ms)
	kParamMakeup = 7,    // メイクアップゲイン(dB)
	kParamDetect = 8,    // 検出(0 = Peak、1 = RMS)
	kParamMix = 9,       // 原音との混ぜ具合(%、100 で普通のコンプ)
	kParamScHpf = 10,    // 検出の低域カット(Hz、20 でオフ)
};
static constexpr int kNumParams = 11;

static constexpr Madoi::ParamSpec kSpecThreshold {-60.0, 0.0, -18.0, false};
static constexpr Madoi::ParamSpec kSpecRatio {1.0, 20.0, 4.0, true};
static constexpr Madoi::ParamSpec kSpecKnee {0.0, 24.0, 6.0, false};
static constexpr Madoi::ParamSpec kSpecAttack {0.1, 300.0, 10.0, true};
static constexpr Madoi::ParamSpec kSpecRelease {5.0, 3000.0, 100.0, true};
static constexpr Madoi::ParamSpec kSpecMakeup {-12.0, 24.0, 3.0, false};
static constexpr Madoi::ParamSpec kSpecDetect {0.0, 1.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecMix {0.0, 100.0, 100.0, false};
static constexpr Madoi::ParamSpec kSpecScHpf {20.0, 500.0, 20.0, true};

static constexpr double kScHpfOff = 20.5; // これ以下は低域カットなし

inline bool isSwitch (Steinberg::Vst::ParamID id) { return id == kParamDetect; }

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamThreshold: return kSpecThreshold;
		case kParamRatio: return kSpecRatio;
		case kParamKnee: return kSpecKnee;
		case kParamAttack: return kSpecAttack;
		case kParamRelease: return kSpecRelease;
		case kParamMakeup: return kSpecMakeup;
		case kParamMix: return kSpecMix;
		case kParamScHpf: return kSpecScHpf;
		default: return kSpecDetect;
	}
}

// 画面へ渡す値(SharedState::extra)
//  extra[0]: 下げ幅(dB、正)の最大値
//  extra[1]: 検出レベル(dB)+ kLevelOffset の最大値
static constexpr int kExtraReduction = 0;
static constexpr int kExtraLevel = 1;
static constexpr float kLevelOffset = 100.0f;

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜10 の値を double で
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamThreshold;

} // namespace Comp
