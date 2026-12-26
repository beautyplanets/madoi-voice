// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

#include <cmath>

namespace Chorus {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0x3FFA2E68, 0x59F14F55, 0x9559B3E2, 0xA5829EB9);
static const Steinberg::FUID kControllerUID (0xEEB1E6F6, 0x8B084580, 0x9EB50A7D, 0xE27AD744);

#define CHORUS_CATEGORY "Fx|Modulation"

//------------------------------------------------------------------------------
// パラメータ
//  コーラスとフランジャー。遅延なし(元の声はそのまま)
//  - コーラス: 元の声を少し遅らせ、遅れをゆっくり揺らした声(1〜3 声)を重ねる。左右で揺れをずらして広げる
//  - フランジャー: ごく短い遅れを大きく揺らし、繰り返し(フィードバック)で「シュワー」という音にする
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamMode = 2,     // 0 = コーラス、1 = フランジャー
	kParamRate = 3,     // 揺れの速さ(Hz)
	kParamDepth = 4,    // 揺れの深さ(%)
	kParamDelay = 5,    // 遅れ(ms)。コーラスは中心、フランジャーは最大
	kParamFeedback = 6, // 繰り返し(%、負は位相を反転)
	kParamVoices = 7,   // 重ねる声の数(コーラスのみ)
	kParamWidth = 8,    // 左右の揺れのずれ(%、100 で半周期)
	kParamMix = 9,      // 揺らした音の割合(%)
	kParamLowCut = 10,  // 揺らした音の低域カット(Hz)
	kParamHighCut = 11, // 揺らした音の高域カット(Hz)
};
static constexpr int kNumParams = 12;

enum Mode
{
	kModeChorus = 0,
	kModeFlanger = 1,
};

static constexpr Madoi::ParamSpec kSpecMode {0.0, 1.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecRate {0.05, 5.0, 0.8, true};
static constexpr Madoi::ParamSpec kSpecDepth {0.0, 100.0, 50.0, false};
static constexpr Madoi::ParamSpec kSpecDelay {0.5, 30.0, 12.0, true};
static constexpr Madoi::ParamSpec kSpecFeedback {-95.0, 95.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecVoices {1.0, 3.0, 2.0, false};
static constexpr Madoi::ParamSpec kSpecWidth {0.0, 100.0, 70.0, false};
static constexpr Madoi::ParamSpec kSpecMix {0.0, 100.0, 50.0, false};
static constexpr Madoi::ParamSpec kSpecLowCut {20.0, 2000.0, 120.0, true};
static constexpr Madoi::ParamSpec kSpecHighCut {1000.0, 20000.0, 12000.0, true};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

static constexpr double kLowCutOff = 20.5;
static constexpr double kHighCutOff = 19500.0;
static constexpr double kMaxDelayMs = 40.0;
static constexpr double kFlangerMinMs = 0.25; // フランジャーの最短の遅れ

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamMode: return kSpecMode;
		case kParamRate: return kSpecRate;
		case kParamDepth: return kSpecDepth;
		case kParamDelay: return kSpecDelay;
		case kParamFeedback: return kSpecFeedback;
		case kParamVoices: return kSpecVoices;
		case kParamWidth: return kSpecWidth;
		case kParamMix: return kSpecMix;
		case kParamLowCut: return kSpecLowCut;
		case kParamHighCut: return kSpecHighCut;
		default: return kSpecSwitch;
	}
}

inline int roundIndex (double plain, int count)
{
	const int i = static_cast<int> (plain + 0.5);
	return i < 0 ? 0 : (i >= count ? count - 1 : i);
}

// 遅れ(ms)。phase は揺れの位置(0〜1)
//  コーラス: 中心 ± 中心 × 0.45 × 深さ の正弦波
//  フランジャー: 最大 と 最大 − (最大 − 最短) × 深さ の間を三角波で
inline double delayAt (int mode, double delayMs, double depth, double phase)
{
	constexpr double kTwoPi = 6.283185307179586;
	if (mode == kModeFlanger)
	{
		const double hi = delayMs > kFlangerMinMs + 0.1 ? delayMs : kFlangerMinMs + 0.1;
		const double lo = hi - (hi - kFlangerMinMs) * depth;
		double t = phase - static_cast<long long> (phase);
		if (t < 0.0)
			t += 1.0;
		const double tri = t < 0.5 ? t * 2.0 : 2.0 - t * 2.0; // 0〜1〜0
		return lo + (hi - lo) * tri;
	}
	const double d = delayMs + delayMs * 0.45 * depth * std::sin (kTwoPi * phase);
	return d > 0.3 ? d : 0.3;
}

// 画面へ渡す値(SharedState::extra)
//  extra[0]: 揺れの位置(0〜1)× 1000 + 1。画面のフレームの間の最大(折り返しの直後は前の値になるが、表示用なので気にしない)
//  extra[1]: 揺らした音の出力レベル(dB)+ kOffset
static constexpr int kExtraPhase = 0;
static constexpr int kExtraWet = 1;
static constexpr float kOffset = 100.0f;

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜11 の値を double で
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamMode;

} // namespace Chorus
