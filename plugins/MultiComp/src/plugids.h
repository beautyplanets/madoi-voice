// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace MultiComp {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0xEC913517, 0x2B964C95, 0x9C021643, 0x58A6E5F4);
static const Steinberg::FUID kControllerUID (0x48A0A2D2, 0xAB9044BF, 0xB10FB0D3, 0x5C805AFE);

#define MULTICOMP_CATEGORY "Fx|Dynamics"

//------------------------------------------------------------------------------
// パラメータ
//  3 バンドのコンプ(遅延なし)。帯域は Linkwitz-Riley 4 次で分ける(足すと周波数特性は平ら)
//  バンドごとのパラメータは kParamBandBase + バンド × kBandStride + 項目
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamXoverLow = 2,  // 低域 / 中域の境目(Hz)
	kParamXoverHigh = 3, // 中域 / 高域の境目(Hz)
	kParamKnee = 4,      // ニーの幅(dB、全バンド共通)
	kParamMaster = 5,    // マスターのゲイン(dB、プリセットに含む)
	kParamBandBase = 6,
};
enum BandItem
{
	kBandThreshold = 0, // dB
	kBandRatio,         // n:1
	kBandAttack,        // ms
	kBandRelease,       // ms
	kBandDetect,        // 0 = Peak、1 = RMS
	kBandGain,          // メイクアップ(dB)
	kBandActive,        // オフにするとその帯域は素通し
	kBandSolo,          // ソロ(どれかがオンなら、オンの帯域だけ鳴らす)
	kBandStride
};
static constexpr int kBands = 3;
static constexpr int kNumParams = kParamBandBase + kBands * kBandStride; // 30

inline Steinberg::Vst::ParamID bandParam (int band, int item)
{
	return static_cast<Steinberg::Vst::ParamID> (kParamBandBase + band * kBandStride + item);
}
inline int bandItemOf (Steinberg::Vst::ParamID id) { return id >= kParamBandBase ? (id - kParamBandBase) % kBandStride : -1; }

static constexpr Madoi::ParamSpec kSpecXoverLow {40.0, 1000.0, 200.0, true};
static constexpr Madoi::ParamSpec kSpecXoverHigh {1000.0, 16000.0, 5000.0, true};
static constexpr Madoi::ParamSpec kSpecKnee {0.0, 24.0, 6.0, false};
static constexpr Madoi::ParamSpec kSpecMaster {-12.0, 12.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecThreshold {-60.0, 0.0, -20.0, false};
static constexpr Madoi::ParamSpec kSpecRatio {1.0, 20.0, 3.0, true};
static constexpr Madoi::ParamSpec kSpecAttack {0.1, 500.0, 20.0, true};
static constexpr Madoi::ParamSpec kSpecRelease {5.0, 3000.0, 200.0, true};
static constexpr Madoi::ParamSpec kSpecGain {-12.0, 12.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecSwitchOff {0.0, 1.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecSwitchOn {0.0, 1.0, 1.0, false};

inline bool isSwitch (Steinberg::Vst::ParamID id)
{
	const int item = bandItemOf (id);
	return item == kBandDetect || item == kBandActive || item == kBandSolo;
}

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamXoverLow: return kSpecXoverLow;
		case kParamXoverHigh: return kSpecXoverHigh;
		case kParamKnee: return kSpecKnee;
		case kParamMaster: return kSpecMaster;
		default: break;
	}
	switch (bandItemOf (id))
	{
		case kBandThreshold: return kSpecThreshold;
		case kBandRatio: return kSpecRatio;
		case kBandAttack: return kSpecAttack;
		case kBandRelease: return kSpecRelease;
		case kBandGain: return kSpecGain;
		case kBandActive: return kSpecSwitchOn;
		default: return kSpecSwitchOff;
	}
}

// 中域 / 高域の境目は、低域 / 中域の境目の 1.25 倍以上にする
static constexpr double kMinXoverRatio = 1.25;

// 画面へ渡す値(SharedState::extra)
//  extra[0..2]: バンドごとの下げ幅(dB、正)の最大値
//  extra[3..5]: バンドごとの検出レベル(dB)+ kLevelOffset の最大値
static constexpr int kExtraReduction = 0;
static constexpr int kExtraLevel = 3;
static constexpr float kLevelOffset = 100.0f;

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜29 の値を double で(スイッチは 0/1)
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamXoverLow;

} // namespace MultiComp
