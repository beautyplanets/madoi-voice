// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Leveler {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0x63C5C21A, 0x013C4556, 0xB5B5E5B4, 0xB89912CC);
static const Steinberg::FUID kControllerUID (0x01071580, 0x9B084C58, 0xA8DC36CE, 0x679E20E3);

#define LEVELER_CATEGORY "Fx|Dynamics"

//------------------------------------------------------------------------------
// パラメータ
//  声の大きさを測り、目標との差(× 寄せる割合)の分だけ音量を上げ下げする(遅延なし)
//  上げ下げの速さと検出の重みは、dsp.h にある
//  感度より小さい音(しゃべっていない間・息・部屋の音)では動かさず、その時の補正を保つ
//  サイドチェーン(音楽など)を入れると、目標を音楽の大きさに寄せられる
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamTarget = 2,      // 目標の大きさ(dBFS、検出レベルで)
	kParamRangeDown = 3,   // 下げる量の上限(dB、正の値)
	kParamRangeUp = 4,     // 上げる量の上限(dB)
	kParamSensitivity = 5, // これより小さい音では補正を動かさない(dBFS)
	kParamSpeed = 6,       // 速さ(ms)。400 が標準、小さいほど速い(すべての時定数を 速さ/400 倍)
	kParamMusicFollow = 7, // 目標を音楽に寄せる割合(%)
	kParamMusicOffset = 8, // 音楽に寄せるとき、声を音楽より何 dB 大きくするか
	kParamRide = 9,        // 今の補正量(dB)。プラグインが出す読み取り専用の値(自動化の記録用)
	kParamAmount = 10,     // 寄せる割合(%)。100 = 目標ぴったりまで、70 = 差の 7 割だけ(標準)
};
static constexpr int kNumParams = 11;

static constexpr Madoi::ParamSpec kSpecTarget {-42.0, 0.0, -22.0, false};
static constexpr Madoi::ParamSpec kSpecRangeDown {0.0, 24.0, 6.0, false};
static constexpr Madoi::ParamSpec kSpecRangeUp {0.0, 24.0, 6.0, false};
static constexpr Madoi::ParamSpec kSpecSensitivity {-80.0, -10.0, -48.0, false};
static constexpr Madoi::ParamSpec kSpecSpeed {50.0, 3000.0, 400.0, true};
static constexpr Madoi::ParamSpec kSpecMusicFollow {0.0, 100.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecMusicOffset {-6.0, 20.0, 6.0, false};
static constexpr Madoi::ParamSpec kSpecRide {-30.0, 30.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecAmount {0.0, 100.0, 70.0, false};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamTarget: return kSpecTarget;
		case kParamRangeDown: return kSpecRangeDown;
		case kParamRangeUp: return kSpecRangeUp;
		case kParamSensitivity: return kSpecSensitivity;
		case kParamSpeed: return kSpecSpeed;
		case kParamMusicFollow: return kSpecMusicFollow;
		case kParamMusicOffset: return kSpecMusicOffset;
		case kParamRide: return kSpecRide;
		case kParamAmount: return kSpecAmount;
		default: return kSpecSwitch;
	}
}

// 画面へ渡す値(SharedState::extra)。dB の値は kOffset を足して正にしてある(PeakValue は最大値を取るため)
//  extra[0]: 入力の検出レベル + kOffset の最大
//  extra[1]: 補正量 + kOffset の最大、extra[2]: kOffset − 補正量 の最大(最小の補正量を戻せる)
//  extra[3]: 補正を動かしていれば 1(声を検出中)
//  extra[4]: 出力の検出レベル + kOffset の最大
//  extra[5]: 音楽(サイドチェーン)のレベル + kOffset の最大
//  extra[6]: 実際に使っている目標 + kOffset
//  extra[7]: サイドチェーンが来ていれば 1
static constexpr int kExtraInLevel = 0;
static constexpr int kExtraRideMax = 1;
static constexpr int kExtraRideMinNeg = 2;
static constexpr int kExtraActive = 3;
static constexpr int kExtraOutLevel = 4;
static constexpr int kExtraMusicLevel = 5;
static constexpr int kExtraTarget = 6;
static constexpr int kExtraExternal = 7;
static constexpr float kOffset = 100.0f;

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜8 の値を double で
//  2: 1 の後ろに ID 10(寄せる割合)を double で
static constexpr Steinberg::int32 kStateVersion = 2;
static constexpr Steinberg::Vst::ParamID kSavedIds[] = {kParamTarget,      kParamRangeDown,   kParamRangeUp,
                                                        kParamSensitivity, kParamSpeed,       kParamMusicFollow,
                                                        kParamMusicOffset, kParamAmount};
static constexpr int kNumSaved = 8;
static constexpr int kNumSavedV1 = 7; // 版 1 の保存データに入っている数(先頭から)

inline int savedIndex (Steinberg::Vst::ParamID id)
{
	for (int i = 0; i < kNumSaved; ++i)
		if (kSavedIds[i] == id)
			return i;
	return -1;
}

} // namespace Leveler
