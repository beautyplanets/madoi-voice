// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "ducker.h"
#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Reverb {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0x06FA17B0, 0xC2E24946, 0xB8407001, 0xB4B95339);
static const Steinberg::FUID kControllerUID (0xF07A2011, 0x324B4CEC, 0x8828819C, 0xFC91B370);

#define REVERB_CATEGORY "Fx|Reverb"

//------------------------------------------------------------------------------
// パラメータ
//  音は「原音」「初期反射」「残響」の 3 つでできている。部屋の大きさと距離から、反射の時刻・強さと
//  残響の量を決め、全体の聞こえる音量はほぼ一定に保つ(距離を変えても音量が落ちない)。
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamRoomSize = 2,  // 部屋の大きさ(m³)
	kParamDistance = 3,  // 音源までの距離(m)
	kParamDimension = 4, // 反射の広がり方(1 = 線、2 = 板、3 = 部屋、3.99 = それ以上)
	kParamLink = 5,      // 残響の始まりと量を、初期反射に自動で合わせる
	kParamBalance = 6,   // 残響 ↔ 原音+反射(dB、+ で残響が多い)
	kParamDecay = 7,     // 残響時間(秒、-60dB まで)
	kParamPreDelay = 8,  // 残響が始まるまで(ms、Link オフのとき)
	kParamDensity = 9,   // 残響の立ち上がりの密度(0〜1)
	kParamErLowCut = 10, // 初期反射の低域カット(Hz)
	kParamRevShelf = 11, // 残響の入口の高域シェルフ(dB)
	kParamErAbsorb = 12, // 初期反射の高域吸収(dB)
	kParamHiFreq = 13,   // シェルフと吸収の周波数(Hz)
	kParamLfFreq = 14,   // 低域の残響時間を変える境目(Hz)
	kParamLfRatio = 15,  // 低域の残響時間の倍率
	kParamHfRatio = 16,  // 高域の残響時間の倍率
	kParamHfFreq = 17,   // 高域の残響時間を変える境目(Hz)
	kParamDirectOn = 18,
	kParamDirectGain = 19,
	kParamEarlyOn = 20,
	kParamEarlyGain = 21,
	kParamReverbOn = 22,
	kParamReverbGain = 23,
	kParamDuckAmount = 24,  // ダッキング: 歌っている間に響き(初期反射と残響)を下げる量(%)。0 で何もしない
	kParamDuckSens = 25,    // ダッキング: 歌っているかの判定の敏感さ(%)
	kParamDuckRelease = 26, // ダッキング: 歌い終わってから戻る時間(ms)
};
static constexpr int kNumParams = 27;
static constexpr int kNumParamsV2 = 24; // 版 2 の保存データにあるパラメータの数

static constexpr Madoi::ParamSpec kSpecRoomSize {20.0, 30000.0, 500.0, true};
static constexpr Madoi::ParamSpec kSpecDistance {0.3, 40.0, 3.0, true};
static constexpr Madoi::ParamSpec kSpecDimension {1.0, 3.99, 3.0, false};
static constexpr Madoi::ParamSpec kSpecBalance {-12.0, 12.0, 6.0, false};
static constexpr Madoi::ParamSpec kSpecDecay {0.1, 15.0, 0.8, true};
static constexpr Madoi::ParamSpec kSpecPreDelay {10.0, 250.0, 40.0, false};
static constexpr Madoi::ParamSpec kSpecDensity {0.0, 1.0, 0.7, false};
static constexpr Madoi::ParamSpec kSpecErLowCut {16.0, 1000.0, 16.0, true};
static constexpr Madoi::ParamSpec kSpecRevShelf {-18.0, 0.0, -3.0, false};
static constexpr Madoi::ParamSpec kSpecErAbsorb {-18.0, 0.0, -5.0, false};
static constexpr Madoi::ParamSpec kSpecHiFreq {1000.0, 16000.0, 5000.0, true};
static constexpr Madoi::ParamSpec kSpecLfFreq {40.0, 2000.0, 250.0, true};
static constexpr Madoi::ParamSpec kSpecLfRatio {0.1, 2.0, 0.8, false};
static constexpr Madoi::ParamSpec kSpecHfRatio {0.1, 2.0, 0.4, false};
static constexpr Madoi::ParamSpec kSpecHfFreq {1000.0, 16000.0, 5000.0, true};
static constexpr Madoi::ParamSpec kSpecPartGain {-24.0, 6.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 1.0, false}; // オン/オフ(0.5 以上でオン)

inline bool isSwitch (Steinberg::Vst::ParamID id)
{
	return id == kParamLink || id == kParamDirectOn || id == kParamEarlyOn || id == kParamReverbOn;
}

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamRoomSize: return kSpecRoomSize;
		case kParamDistance: return kSpecDistance;
		case kParamDimension: return kSpecDimension;
		case kParamBalance: return kSpecBalance;
		case kParamDecay: return kSpecDecay;
		case kParamPreDelay: return kSpecPreDelay;
		case kParamDensity: return kSpecDensity;
		case kParamErLowCut: return kSpecErLowCut;
		case kParamRevShelf: return kSpecRevShelf;
		case kParamErAbsorb: return kSpecErAbsorb;
		case kParamHiFreq: return kSpecHiFreq;
		case kParamLfFreq: return kSpecLfFreq;
		case kParamLfRatio: return kSpecLfRatio;
		case kParamHfRatio: return kSpecHfRatio;
		case kParamHfFreq: return kSpecHfFreq;
		case kParamDirectGain:
		case kParamEarlyGain:
		case kParamReverbGain: return kSpecPartGain;
		case kParamDuckAmount: return Madoi::kSpecDuckAmount;
		case kParamDuckSens: return Madoi::kSpecDuckSens;
		case kParamDuckRelease: return Madoi::kSpecDuckRelease;
		default: return kSpecSwitch;
	}
}

// 保存データ
//  3: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜26 の値を double で(スイッチは 0/1)
//  2: ダッキング(ID 24〜26)が無い。読むとダッキングは初期値(量 0% = 何もしない)
//  (版 1 は別のパラメータ構成だったので読まない)
static constexpr Steinberg::int32 kStateVersion = 3;

// 画面へ渡す値(SharedState::extra)。画面の 1 フレームの間の最大
//  extra[0]: ダッキングで下げている量(dB、正)
//  extra[1]: 歌っていると判定していれば 1
static constexpr int kExtraDuck = 0;
static constexpr int kExtraSinging = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamRoomSize;

} // namespace Reverb
