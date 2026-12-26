// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include <algorithm>
#include <cmath>

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace DeRev {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0xC446B84D, 0x9C064935, 0xA844B4C0, 0x90A4F800);
static const Steinberg::FUID kControllerUID (0x51373F16, 0x2E7F4009, 0xA1E67E47, 0x86FEB288);

#define DEREV_CATEGORY "Fx|Restoration"

//------------------------------------------------------------------------------
// パラメータ
//  部屋の響きを引く。2 つのセクションは独立していて、量を 0 にすればそのセクションは何もしない
//   Tail: 声の後に残る残響を弱める(短時間フーリエ変換で、残響の見積もりを引く)
//   Box : 低中域の箱鳴り(既定の中心 400Hz)が溜まって突き出たときだけ、その帯域を下げる
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamTailAmount = 2, // 残響を引く強さ(%)
	kParamBoxAmount = 3,  // 箱鳴りを引く強さ(%)
	kParamWindow = 4,     // 分析窓(ms)。実際の遅延はこれ以下の 2 のべき乗のサンプル数
	kParamRoom = 5,       // 部屋の残響時間の目安(秒)
	kParamBoxFreq = 6,    // 箱鳴りの中心(Hz)
	kParamListen = 7,     // 引いている成分だけを聞く
	kParamSensitivity = 8, // 残響・箱鳴りとして拾う敏感さ(%)。50 が版 1 と同じ判定
};
static constexpr int kNumParams = 9;
static constexpr int kNumParamsV1 = 8; // 版 1 の保存データにあるパラメータの数

static constexpr Madoi::ParamSpec kSpecTailAmount {0.0, 100.0, 50.0, false};
static constexpr Madoi::ParamSpec kSpecBoxAmount {0.0, 100.0, 30.0, false};
static constexpr Madoi::ParamSpec kSpecWindow {0.0, 80.0, 20.0, false};
static constexpr Madoi::ParamSpec kSpecRoom {0.2, 2.0, 0.6, true};
static constexpr Madoi::ParamSpec kSpecBoxFreq {200.0, 1000.0, 400.0, true};
static constexpr Madoi::ParamSpec kSpecSensitivity {0.0, 100.0, 50.0, false};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamTailAmount: return kSpecTailAmount;
		case kParamBoxAmount: return kSpecBoxAmount;
		case kParamWindow: return kSpecWindow;
		case kParamRoom: return kSpecRoom;
		case kParamBoxFreq: return kSpecBoxFreq;
		case kParamSensitivity: return kSpecSensitivity;
		default: return kSpecSwitch;
	}
}

static constexpr double kMaxBoxCutDb = 12.0; // 箱鳴りの量 100% のときのいちばん深いカット
static constexpr int kMinFft = 128;
static constexpr int kMaxFft = 8192;

// 分析窓(ms)→ 短時間フーリエ変換の長さ(サンプル)。窓以下でいちばん長い 2 のべき乗(128 以上)。
// 遅延はこの長さ − 1(窓が短すぎるときは 127 サンプルになり、窓より長くなる)
inline int fftSizeFor (double windowMs, double sampleRate)
{
	const double limit = kSpecWindow.clamp (windowMs) * 0.001 * sampleRate;
	int n = kMinFft;
	while (n * 2 <= limit && n * 2 <= kMaxFft)
		n *= 2;
	return n;
}

// 画面へ渡す値(SharedState::extra)。画面の 1 フレームの間の最大
//  extra[0]: Tail が引いている量(dB、正。声の帯域のパワーで重みを付けた平均)
//  extra[1]: Box が引いている量(dB、正)
//  extra[2]: 今の遅延(ms)
//  extra[3]: 入力のレベル(dBFS)+ kOffset
static constexpr int kExtraTail = 0;
static constexpr int kExtraBox = 1;
static constexpr int kExtraLatency = 2;
static constexpr int kExtraLevel = 3;
static constexpr float kOffset = 150.0f;

// 保存データ
//  2: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜8 の値を double で
//  1: ID 2〜7 まで。読むと敏感さ = 50%(版 1 と同じ判定)
static constexpr Steinberg::int32 kStateVersion = 2;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamTailAmount;

} // namespace DeRev
