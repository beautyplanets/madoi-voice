// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Exciter {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0x66FCD1C0, 0x27854F9B, 0xA4E45F0F, 0x8B139D9E);
static const Steinberg::FUID kControllerUID (0xD4B32E80, 0xADE94255, 0xA0F55E60, 0xB90CB85A);

#define EXCITER_CATEGORY "Fx|Distortion"

//------------------------------------------------------------------------------
// パラメータ
//  声の高域に倍音を足して、こもりを抜く(エキサイター)。遅延なし
//  - 「元にする帯域」(周波数〜約 7.5kHz)から 2 倍・3 倍の倍音を作って足す
//  - 歯擦音(サ行)が強いときは足す量を下げる
//  - 空気感: 高い所の持ち上げ(シェルフ)
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamFreq = 2,      // 元にする帯域の下端(Hz)
	kParamAmount = 3,    // 倍音の量(%)
	kParamCharacter = 4, // 0 = 2 倍音だけ(やわらかい)〜 100 = 3 倍音だけ(はっきり)
	kParamAir = 5,       // 空気感(dB)
	kParamAirFreq = 6,   // 空気感の周波数(Hz)
	kParamGuard = 7,     // 歯擦音で下げる量(dB)
};
static constexpr int kNumParams = 8;

static constexpr Madoi::ParamSpec kSpecFreq {1000.0, 8000.0, 3000.0, true};
static constexpr Madoi::ParamSpec kSpecAmount {0.0, 100.0, 30.0, false};
static constexpr Madoi::ParamSpec kSpecCharacter {0.0, 100.0, 30.0, false};
static constexpr Madoi::ParamSpec kSpecAir {0.0, 10.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecAirFreq {6000.0, 16000.0, 10000.0, true};
static constexpr Madoi::ParamSpec kSpecGuard {0.0, 24.0, 6.0, false};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamFreq: return kSpecFreq;
		case kParamAmount: return kSpecAmount;
		case kParamCharacter: return kSpecCharacter;
		case kParamAir: return kSpecAir;
		case kParamAirFreq: return kSpecAirFreq;
		case kParamGuard: return kSpecGuard;
		default: return kSpecSwitch;
	}
}

// 元にする帯域の上端(3 倍音がナイキストを超えないように)
inline double sourceTopHz (double sampleRate)
{
	const double top = sampleRate / 6.4;
	return top < 7500.0 ? top : 7500.0;
}

// 画面へ渡す値(SharedState::extra)。画面の 1 フレームの間の最大
//  extra[0]: 足した倍音のレベル(dB)+ kOffset
//  extra[1]: 元の声のレベル(dB)+ kOffset
//  extra[2]: 歯擦音で下げている量(dB、正の値)
static constexpr int kExtraHarm = 0;
static constexpr int kExtraInput = 1;
static constexpr int kExtraGuard = 2;
static constexpr float kOffset = 100.0f;

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜7 の値を double で
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamFreq;

} // namespace Exciter
