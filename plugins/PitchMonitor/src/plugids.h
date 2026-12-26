// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace PitchMonitor {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0xB7620DC4, 0x847F40EB, 0x937D6896, 0x58153CA3);
static const Steinberg::FUID kControllerUID (0x6CB2DA80, 0xAE204CA1, 0xBB7924C9, 0xD8B6D2F9);

#define PITCHMONITOR_CATEGORY "Fx|Analyzer"

//------------------------------------------------------------------------------
// パラメータ
//  音は変えない(表示だけ)。解析は画面の側で行う(画面を閉じていれば負荷はほぼ 0)
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,     // 使わない(音は常にそのまま)。ほかのプラグインとそろえるために置く
	kParamOutputGain = 1,
	kParamRefA4 = 2,      // 基準の A4(Hz)
	kParamHistory = 3,    // 音高の流れの長さ(秒)
	kParamThreshold = 4,  // これより小さい音は音高を測らない(dBFS)
	kParamNames = 5,      // 音名の表記(0 = C D E、1 = ドレミ)
	kParamFreeze = 6,     // 表示を止める
	kParamPeaks = 7,      // スペクトルで音名を出すピークの数
};
static constexpr int kNumParams = 8;

static constexpr Madoi::ParamSpec kSpecRefA4 {415.0, 466.0, 440.0, false};
static constexpr Madoi::ParamSpec kSpecHistory {2.0, 30.0, 10.0, false};
static constexpr Madoi::ParamSpec kSpecThreshold {-80.0, -20.0, -50.0, false};
static constexpr Madoi::ParamSpec kSpecPeaks {0.0, 8.0, 5.0, false};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamRefA4: return kSpecRefA4;
		case kParamHistory: return kSpecHistory;
		case kParamThreshold: return kSpecThreshold;
		case kParamPeaks: return kSpecPeaks;
		default: return kSpecSwitch;
	}
}

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜7 の値を double で
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamRefA4;

} // namespace PitchMonitor
