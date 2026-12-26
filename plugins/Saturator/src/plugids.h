// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Saturator {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0x7D3A61C4, 0x5E2B4F18, 0x9C47A0D2, 0x3B86E95F);
static const Steinberg::FUID kControllerUID (0x41F09B27, 0xC6D84E3A, 0xB1257F6E, 0x8A93D04C);

#define SATURATOR_CATEGORY "Fx|Distortion"

//------------------------------------------------------------------------------
// パラメータ
//  歌声全体を穏やかに飽和させ、厚みと前に出る感じを作る(テープ / 真空管風の柔らかい飽和 1 種類)
//  音量は自動で補償する(量を変えても聴感の音量はほぼ変わらない)
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamAmount = 2, // 飽和の深さ(%)
	kParamMix = 3,    // 原音との混合(%)。100% で飽和した音だけ
};
static constexpr int kNumParams = 4;

static constexpr Madoi::ParamSpec kSpecAmount {0.0, 100.0, 40.0, false};
static constexpr Madoi::ParamSpec kSpecMix {0.0, 100.0, 100.0, false};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamAmount: return kSpecAmount;
		case kParamMix: return kSpecMix;
		default: return kSpecSwitch;
	}
}

// 量(%) → 飽和させる前に持ち上げる量(dB)。0% で -12dB(ほとんど飽和しない)、100% で +30dB
static constexpr double kDriveMinDb = -12.0;
static constexpr double kDriveMaxDb = 30.0;
inline double amountToDriveDb (double percent) { return kDriveMinDb + (kDriveMaxDb - kDriveMinDb) * percent / 100.0; }
// 量(%) → 偶数次の倍音を作る偏り(0〜0.35)
inline double amountToBias (double percent) { return 0.35 * percent / 100.0; }

// 画面へ渡す値(SharedState::extra)。画面の 1 フレームの間の最大
//  extra[0]: 入力のレベル(RMS、dBFS)+ kOffset
//  extra[1]: 出力のレベル(RMS、出力ゲインの前、dBFS)+ kOffset
//  extra[2]: 自動ゲイン補償の量(dB)+ kOffset
//  extra[3]: 飽和で削れた量(dB、正の値。飽和した音のピークが元の音より小さくなった分)
static constexpr int kExtraIn = 0;
static constexpr int kExtraOut = 1;
static constexpr int kExtraComp = 2;
static constexpr int kExtraSquash = 3;
static constexpr float kOffset = 150.0f;

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜3 の値を double で
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamAmount;

} // namespace Saturator
