// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include <algorithm>
#include <cmath>

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Resonance {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0x9775D261, 0x39704751, 0xA0EAE56A, 0x96383509);
static const Steinberg::FUID kControllerUID (0xB3319385, 0xD1EB48D8, 0x94D5E62E, 0xE17DC669);

#define RESONANCE_CATEGORY "Fx|EQ"

//------------------------------------------------------------------------------
// パラメータ
//  歌の大声・高音で、中高域の特定の帯域だけが突き出て刺さる共鳴を、その帯域だけその間だけ下げる(段階 1: 6 バンド)
//  突き出ているか = 両隣のバンドの平均よりどれだけ大きいか(絶対の大きさでは判定しない)
//  サ行・息(無声音)と無音では発動しない
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamAmount = 2,    // 抑制の最大量(%)。100% で 10dB
	kParamSens = 3,      // 敏感さ(%)
	kParamLookahead = 4, // 先読み(ms)。そのまま遅延になる。1ms 刻み
	kParamRangeLow = 5,  // 対象帯域の下限(Hz)
	kParamRangeHigh = 6, // 対象帯域の上限(Hz)
	kParamListen = 7,    // 抑えている成分だけを聞く
};
static constexpr int kNumParams = 8;
static constexpr int kBands = 6;

static constexpr Madoi::ParamSpec kSpecAmount {0.0, 100.0, 50.0, false};
static constexpr Madoi::ParamSpec kSpecSens {0.0, 100.0, 50.0, false};
static constexpr Madoi::ParamSpec kSpecLookahead {0.0, 40.0, 10.0, false};
static constexpr Madoi::ParamSpec kSpecRangeLow {500.0, 4000.0, 1000.0, true};
static constexpr Madoi::ParamSpec kSpecRangeHigh {3000.0, 12000.0, 8000.0, true};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamAmount: return kSpecAmount;
		case kParamSens: return kSpecSens;
		case kParamLookahead: return kSpecLookahead;
		case kParamRangeLow: return kSpecRangeLow;
		case kParamRangeHigh: return kSpecRangeHigh;
		default: return kSpecSwitch;
	}
}

static constexpr double kMaxCutDb = 10.0;   // 量 100% のときのいちばん深いカット
static constexpr double kMinRangeRatio = 2.0; // 上限は下限の 2 倍(1 オクターブ)以上に保つ

// 先読み(ms、1ms 刻み)
inline int lookaheadMsOf (double v) { return static_cast<int> (std::lround (kSpecLookahead.clamp (v))); }
// 実際に使う帯域(上限が下限に近すぎるときは上限を上げ、それでも足りなければ下限を下げる)
inline void effectiveRange (double low, double high, double& lo, double& hi)
{
	lo = kSpecRangeLow.clamp (low);
	hi = std::max (kSpecRangeHigh.clamp (high), lo * kMinRangeRatio);
	if (hi > kSpecRangeHigh.max)
	{
		hi = kSpecRangeHigh.max;
		lo = hi / kMinRangeRatio;
	}
}

// 画面へ渡す値(SharedState::extra)。画面の 1 フレームの間の最大
//  extra[0〜5]: バンドごとのカット量(dB、正の値。0 が低い方)
//  extra[6]: 無声音・無音で止めている割合(0〜1)。1 = 完全に止めている
//  extra[7]: 入力のレベル(声の帯域、dBFS)+ kOffset
static constexpr int kExtraCut0 = 0;
static constexpr int kExtraHold = 6;
static constexpr int kExtraLevel = 7;
static constexpr float kOffset = 150.0f;

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜7 の値を double で
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamAmount;

} // namespace Resonance
