// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Denoise {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0x1BADE1C7, 0x31354FC6, 0xB893FD20, 0x799288F1);
static const Steinberg::FUID kControllerUID (0x00C34884, 0x001D4F49, 0x8A6AD408, 0x3A84A437);

#define DENOISE_CATEGORY "Fx|Restoration"

//------------------------------------------------------------------------------
// パラメータ
//  RNNoise(声と雑音を学習済みのニューラルネット)で、しゃべっている最中の雑音も抑える。遅延 20ms
//  抑えすぎると声がこもるので、「抑える量」で元の音を少し残せる
//  RNNoise の「声らしさ」(0〜1)で、しゃべっていない間だけ全体を下げるゲートも付けられる
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamReduction = 2,  // 抑える量の上限(dB)。元の音をこれだけ下げて混ぜる
	kParamGateDepth = 3,  // 声がないときに下げる量(dB)。0 = ゲートなし
	kParamVadThresh = 4,  // 声とみなす「声らしさ」(%)
	kParamGateHold = 5,   // 声がなくなってからゲートを閉じるまでの時間(ms)
};
static constexpr int kNumParams = 6;

static constexpr Madoi::ParamSpec kSpecReduction {0.0, 60.0, 20.0, false};
static constexpr Madoi::ParamSpec kSpecGateDepth {0.0, 60.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecVadThresh {0.0, 100.0, 50.0, false};
static constexpr Madoi::ParamSpec kSpecGateHold {0.0, 1000.0, 250.0, false};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamReduction: return kSpecReduction;
		case kParamGateDepth: return kSpecGateDepth;
		case kParamVadThresh: return kSpecVadThresh;
		case kParamGateHold: return kSpecGateHold;
		default: return kSpecSwitch;
	}
}

// 画面へ渡す値(SharedState::extra)。画面の 1 フレームの間の最大
//  extra[0]: 入力のレベル(dB)+ kOffset
//  extra[1]: 出力のレベル(dB)+ kOffset
//  extra[2]: 声らしさ(0〜1)
//  extra[3]: ゲートで下げている量(dB、正の値)
//  extra[4]: 取り除いた音のレベル(dB)+ kOffset
//  extra[5]: サンプルレート(Hz)。48000 以外では変換して処理する
static constexpr int kExtraIn = 0;
static constexpr int kExtraOut = 1;
static constexpr int kExtraVad = 2;
static constexpr int kExtraGate = 3;
static constexpr int kExtraRemoved = 4;
static constexpr int kExtraRate = 5;
static constexpr float kOffset = 100.0f;

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜5 の値を double で
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamReduction;

} // namespace Denoise
