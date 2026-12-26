// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Gate {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0xDA19AB62, 0xEECA4E1F, 0xA8B4FF58, 0xA06AABEB);
static const Steinberg::FUID kControllerUID (0x007A4B61, 0x00A44A32, 0x92B9CC38, 0xCACB7160);

#define GATE_CATEGORY "Fx|Dynamics"

//------------------------------------------------------------------------------
// パラメータ
//  ゲート: キー(検出用の音)がしきい値を下回ったら、レンジの分だけ音を下げる(遅延なし)
//  ダッキング: キーがしきい値を超えている間、レンジの分だけ音を下げる(声で BGM を下げる、など)
//  キーは自分の音(内部)か、サイドチェーン入力(外部)。キーには低域・高域カットをかけられる
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamThreshold = 2,  // 開く(ダッキングでは下げ始める)レベル(dB)
	kParamHysteresis = 3, // 閉じるレベル = しきい値 − これ(dB)
	kParamRange = 4,      // 下げる量(dB)
	kParamAttack = 5,     // 開く(ダッキングでは下げる)速さ(ms)
	kParamHold = 6,       // キーが下がってから閉じ始めるまで(ms)
	kParamRelease = 7,    // 閉じる(ダッキングでは戻る)速さ(ms)
	kParamKeyHpf = 8,     // キーの低域カット(Hz、20 でオフ)
	kParamKeyLpf = 9,     // キーの高域カット(Hz、20000 でオフ)
	kParamMode = 10,      // 0 = ゲート、1 = ダッキング
	kParamKeySource = 11, // 0 = 内部、1 = 外部(サイドチェーン)
	kParamKeyListen = 12, // 1 = キーを聞く(調整用)
};
static constexpr int kNumParams = 13;

static constexpr Madoi::ParamSpec kSpecThreshold {-80.0, 0.0, -45.0, false};
static constexpr Madoi::ParamSpec kSpecHysteresis {0.0, 20.0, 6.0, false};
static constexpr Madoi::ParamSpec kSpecRange {0.0, 80.0, 20.0, false};
static constexpr Madoi::ParamSpec kSpecAttack {0.05, 100.0, 1.0, true};
static constexpr Madoi::ParamSpec kSpecHold {0.0, 1000.0, 80.0, false};
static constexpr Madoi::ParamSpec kSpecRelease {5.0, 3000.0, 150.0, true};
static constexpr Madoi::ParamSpec kSpecKeyHpf {20.0, 2000.0, 20.0, true};
static constexpr Madoi::ParamSpec kSpecKeyLpf {1000.0, 20000.0, 20000.0, true};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

static constexpr double kKeyHpfOff = 20.5;
static constexpr double kKeyLpfOff = 19500.0;

inline bool isSwitch (Steinberg::Vst::ParamID id) { return id >= kParamMode; }

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamThreshold: return kSpecThreshold;
		case kParamHysteresis: return kSpecHysteresis;
		case kParamRange: return kSpecRange;
		case kParamAttack: return kSpecAttack;
		case kParamHold: return kSpecHold;
		case kParamRelease: return kSpecRelease;
		case kParamKeyHpf: return kSpecKeyHpf;
		case kParamKeyLpf: return kSpecKeyLpf;
		default: return kSpecSwitch;
	}
}

// 画面へ渡す値(SharedState::extra)
//  extra[0]: 下げ幅(dB、正)の最大値
//  extra[1]: キーのレベル(dB)+ kLevelOffset の最大値
//  extra[2]: 外部キーが来ていれば 1
static constexpr int kExtraReduction = 0;
static constexpr int kExtraLevel = 1;
static constexpr int kExtraExternal = 2;
static constexpr float kLevelOffset = 100.0f;

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜12 の値を double で(スイッチは 0/1)
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamThreshold;

} // namespace Gate
