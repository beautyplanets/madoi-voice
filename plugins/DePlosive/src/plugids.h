// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace DePlosive {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0x2CBF0293, 0x24A54D4A, 0xBC8D11EC, 0x7225A389);
static const Steinberg::FUID kControllerUID (0x10AB3947, 0xF93841AD, 0xAA018299, 0x2E85FBAF);

#define DEPLOSIVE_CATEGORY "Fx|Restoration"

//------------------------------------------------------------------------------
// パラメータ
//  破裂音(パ・バなどの吹かれ)の低域だけを、その瞬間だけ下げる。遅延なし(先読みなし)
//  破裂音とみなすのは、次がそろった瞬間
//   - 低域(20〜180Hz)が急に大きくなった
//   - 低域が声の帯域(300Hz〜3kHz)に比べて、ふだんの声の比率よりずっと大きい
//   - 無音(下限)より大きい
//  続く低い声やクレッシェンドでは「急に」「比率」のどちらかが外れるので発動しない
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamStrength = 2, // 抑制の強さ(%)。100% で 18dB
	kParamSens = 3,     // 検出の敏感さ(%)
	kParamListen = 4,   // 検出に使う低域だけを聞く
};
static constexpr int kNumParams = 5;

static constexpr Madoi::ParamSpec kSpecStrength {0.0, 100.0, 60.0, false};
static constexpr Madoi::ParamSpec kSpecSens {0.0, 100.0, 50.0, false};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamStrength: return kSpecStrength;
		case kParamSens: return kSpecSens;
		default: return kSpecSwitch;
	}
}

// 強さ(%) → 最大の減衰量(dB)
static constexpr double kMaxReductionDb = 18.0;
inline double strengthToDb (double percent) { return kMaxReductionDb * percent / 100.0; }

// 画面へ渡す値(SharedState::extra)。画面の 1 フレームの間の最大
//  extra[0]: 今下げている量(dB、正の値)
//  extra[1]: 検出中なら 1
//  extra[2]: 低域のレベル(dBFS)+ kOffset
//  extra[3]: 声の帯域のレベル(dBFS)+ kOffset
//  extra[4]: 発動のしきい値(低域がこれを超えると比率の条件を満たす、dBFS)+ kOffset
static constexpr int kExtraReduce = 0;
static constexpr int kExtraDetect = 1;
static constexpr int kExtraLow = 2;
static constexpr int kExtraMid = 3;
static constexpr int kExtraThresh = 4;
static constexpr float kOffset = 150.0f;

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜4 の値を double で
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamStrength;

} // namespace DePlosive
