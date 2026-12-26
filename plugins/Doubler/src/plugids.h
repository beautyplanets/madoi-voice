// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Doubler {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0xED21F2CE, 0xA7B94E69, 0x8C66D7A3, 0x61054E89);
static const Steinberg::FUID kControllerUID (0xE64BB0B3, 0x02AF4EB1, 0x919B831A, 0x1485E235);

#define DOUBLER_CATEGORY "Fx|Modulation"

//------------------------------------------------------------------------------
// パラメータ
//  元の声はそのまま(遅延なし)。少し遅らせて、音程と時間をゆっくり揺らした声を 1〜4 本重ね、左右に広げる
//  音程は測らない(遅延の長さを揺らすだけ)ので、倍音の多い声でも崩れない
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamVoices = 2,   // 重ねる声の数(1〜4)
	kParamDelay = 3,    // 重ねる声の遅れ(ms、中心)
	kParamSpread = 4,   // 声どうしの遅れの差(ms)
	kParamPitch = 5,    // 音程の揺れ(セント、目安。実際はその 0〜2 倍くらいに散らばる)
	kParamRate = 6,     // 揺れの速さ(Hz)
	kParamWidth = 7,    // 左右の広がり(%)
	kParamLevel = 8,    // 重ねる声の大きさ(dB、全部の合計)
	kParamLowCut = 9,   // 重ねる声の低域カット(Hz)
	kParamHighCut = 10, // 重ねる声の高域カット(Hz)
};
static constexpr int kNumParams = 11;

static constexpr Madoi::ParamSpec kSpecVoices {1.0, 4.0, 2.0, false};
static constexpr Madoi::ParamSpec kSpecDelay {5.0, 60.0, 20.0, false};
static constexpr Madoi::ParamSpec kSpecSpread {0.0, 30.0, 8.0, false};
static constexpr Madoi::ParamSpec kSpecPitch {0.0, 30.0, 8.0, false};
static constexpr Madoi::ParamSpec kSpecRate {0.1, 5.0, 0.8, true};
static constexpr Madoi::ParamSpec kSpecWidth {0.0, 100.0, 80.0, false};
static constexpr Madoi::ParamSpec kSpecLevel {-24.0, 6.0, -6.0, false};
static constexpr Madoi::ParamSpec kSpecLowCut {20.0, 1000.0, 150.0, true};
static constexpr Madoi::ParamSpec kSpecHighCut {2000.0, 20000.0, 10000.0, true};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

static constexpr int kMaxVoices = 4;
static constexpr double kLowCutOff = 20.5;     // これ以下はオフ
static constexpr double kHighCutOff = 19500.0; // これ以上はオフ

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamVoices: return kSpecVoices;
		case kParamDelay: return kSpecDelay;
		case kParamSpread: return kSpecSpread;
		case kParamPitch: return kSpecPitch;
		case kParamRate: return kSpecRate;
		case kParamWidth: return kSpecWidth;
		case kParamLevel: return kSpecLevel;
		case kParamLowCut: return kSpecLowCut;
		case kParamHighCut: return kSpecHighCut;
		default: return kSpecSwitch;
	}
}

// 声の数は整数に丸める
inline int voicesOf (double plain)
{
	const int n = static_cast<int> (plain + 0.5);
	return n < 1 ? 1 : (n > kMaxVoices ? kMaxVoices : n);
}

// 画面へ渡す値(SharedState::extra)
//  extra[0〜3]: 各声の音程のずれの大きさ(セント、絶対値)(画面の 1 フレームの間の最大)
//  extra[4〜7]: 各声の今の遅れ(ms)(画面の 1 フレームの間の最大)
static constexpr int kExtraCents = 0;
static constexpr int kExtraDelay = 4;

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜10 の値を double で
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamVoices;

} // namespace Doubler
