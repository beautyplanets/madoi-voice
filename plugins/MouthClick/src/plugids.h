// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace MouthClick {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0xE39A8AEC, 0x4201460F, 0xB58E551C, 0x113416AF);
static const Steinberg::FUID kControllerUID (0x7D8D27BB, 0x82D54255, 0x9E3A4E1B, 0x2AA677BD);

#define MOUTHCLICK_CATEGORY "Fx|Restoration"

//------------------------------------------------------------------------------
// パラメータ
//  口の粘着音(「チッ」「ネチャッ」という短いクリック)を見つけ、その区間だけ音量を下げる(減衰のみ。波形は作り替えない)
//  モード: Talk = 配信優先(先読み 10ms)、Song = 収録優先(先読み 40ms)。どちらも、後ろを確かめてから下げる
//  クリックとみなすのは、次をすべて満たす所
//   - 2.5kHz 以上が、ふだん(静かな所の大きさ)より急に大きくなり、すぐ戻る
//   - 前が静か(話している・歌っている最中ではない)
//   - 直後に母音が始まらない(子音のアタックを消さないように。Talk は確かめられる長さが短い)
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamMode = 2,   // 0 = Talk(配信優先)、1 = Song(収録優先)
	kParamSens = 3,   // 検出の敏感さ(%)
	kParamAmount = 4, // 減衰の深さ(%)。100% で 48dB
	kParamListen = 5, // 検出した区間だけを聞く
};
static constexpr int kNumParams = 6;

enum Mode
{
	kModeTalk = 0,
	kModeSong = 1,
};
static constexpr double kMaxDepthDb = 48.0; // 深さ 100% のときの減衰
inline double lookaheadMs (int mode) { return mode == kModeSong ? 40.0 : 10.0; }

static constexpr Madoi::ParamSpec kSpecMode {0.0, 1.0, 1.0, false}; // 初期値は Song
static constexpr Madoi::ParamSpec kSpecSens {0.0, 100.0, 50.0, false};
static constexpr Madoi::ParamSpec kSpecAmount {0.0, 100.0, 100.0, false};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamMode: return kSpecMode;
		case kParamSens: return kSpecSens;
		case kParamAmount: return kSpecAmount;
		default: return kSpecSwitch;
	}
}

// 画面へ渡す値(SharedState::extra)。画面の 1 フレームの間の最大
//  extra[0]: 減衰中なら 1(出力側。先読みのぶん遅れる)
//  extra[1]: 減衰した回数の累計(処理を始めてから。増えるだけなので最大で正しく伝わる)
//  extra[2]: 子音のアタックとみなして触らなかった回数の累計
//  extra[3]: 2.5kHz 以上のレベル(dBFS)+ kOffset
//  extra[4]: 発動のしきい値(dBFS)+ kOffset
static constexpr int kExtraRepair = 0;
static constexpr int kExtraCount = 1;
static constexpr int kExtraSkipped = 2;
static constexpr int kExtraHigh = 3;
static constexpr int kExtraThresh = 4;
static constexpr float kOffset = 150.0f;

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜5 の値を double で
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamMode;

} // namespace MouthClick
