// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Retro {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0xCBE71F7A, 0xC4D64E5F, 0xB85B1AA1, 0xB087A247);
static const Steinberg::FUID kControllerUID (0xBBE1716D, 0x29B64313, 0x9F2588B9, 0xC647EAE9);

#define RETRO_CATEGORY "Fx|Filter"

//------------------------------------------------------------------------------
// パラメータ
//  PSG(矩形波)や FM 音源の音を聞きやすく、厚みのある音にする(遅延なし)
//  低音 → 耳あたり → 温かみ(倍音) → やわらかさ(高域の角取り) → 広がり
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamBass = 2,      // 低音(dB、低域シェルフ)
	kParamBassFreq = 3,  // 低音の周波数(Hz)
	kParamHarsh = 4,     // 耳あたり(dB、キンキンする帯域のベル。マイナスで抑える)
	kParamHarshFreq = 5, // 耳あたりの周波数(Hz)
	kParamWarmth = 6,    // 温かみ(%、やわらかい歪みで倍音を足す)
	kParamSoft = 7,      // やわらかさ(Hz、高域を丸める周波数。20000 でオフ)
	kParamWidth = 8,     // 広がり(%、モノラルの音を左右に広げる)
	kParamMix = 9,       // 原音との混ぜ具合(%)
};
static constexpr int kNumParams = 10;

static constexpr Madoi::ParamSpec kSpecBass {0.0, 12.0, 2.0, false};
static constexpr Madoi::ParamSpec kSpecBassFreq {40.0, 400.0, 120.0, true};
static constexpr Madoi::ParamSpec kSpecHarsh {-12.0, 6.0, -1.5, false};
static constexpr Madoi::ParamSpec kSpecHarshFreq {1000.0, 8000.0, 3200.0, true};
static constexpr Madoi::ParamSpec kSpecWarmth {0.0, 100.0, 30.0, false};
static constexpr Madoi::ParamSpec kSpecSoft {2000.0, 20000.0, 20000.0, true};
static constexpr Madoi::ParamSpec kSpecWidth {0.0, 100.0, 50.0, false};
static constexpr Madoi::ParamSpec kSpecMix {0.0, 100.0, 100.0, false};

static constexpr double kSoftOff = 19500.0;

inline bool isSwitch (Steinberg::Vst::ParamID) { return false; }

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamBass: return kSpecBass;
		case kParamBassFreq: return kSpecBassFreq;
		case kParamHarsh: return kSpecHarsh;
		case kParamHarshFreq: return kSpecHarshFreq;
		case kParamWarmth: return kSpecWarmth;
		case kParamSoft: return kSpecSoft;
		case kParamWidth: return kSpecWidth;
		default: return kSpecMix;
	}
}

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜9 の値を double で
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamBass;

} // namespace Retro
