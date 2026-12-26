// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Breath {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0xBCC4F651, 0x4E0547C9, 0xB173F3DD, 0x8AF41A36);
static const Steinberg::FUID kControllerUID (0x85A6AFD4, 0xBAEA42DE, 0xA6160670, 0x93B4B72C);

#define BREATH_CATEGORY "Fx|Dynamics"

//------------------------------------------------------------------------------
// パラメータ
//  息の音(ブレス)を下げる。先読み約 90ms(その分遅れる)
//  息とみなすのは、次をすべて満たす 10ms ごとの区間が 80ms 以上続いた所
//   - 声(音程のある音)ではない
//   - 声の大きさより「声との差」以上小さい(サ行・ハ行などの子音は声に近い大きさなので外れる)
//   - 無音(下限)より大きい
//   - 雑音らしい(スペクトルが平ら)
//   - 4kHz 以上に偏っていない(サ行・シャ行は外す)
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamReduction = 2, // 下げる量(dB)
	kParamMargin = 3,    // 声との差(dB)
	kParamFloor = 4,     // 下限(dBFS)。これより小さい所は無音として触らない
	kParamSens = 5,      // 雑音らしさの判定の甘さ(%)
	kParamListen = 6,    // 取り除いた音だけを聞く
};
static constexpr int kNumParams = 7;

static constexpr Madoi::ParamSpec kSpecReduction {0.0, 40.0, 12.0, false};
static constexpr Madoi::ParamSpec kSpecMargin {6.0, 30.0, 14.0, false};
static constexpr Madoi::ParamSpec kSpecFloor {-90.0, -40.0, -70.0, false};
static constexpr Madoi::ParamSpec kSpecSens {0.0, 100.0, 50.0, false};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamReduction: return kSpecReduction;
		case kParamMargin: return kSpecMargin;
		case kParamFloor: return kSpecFloor;
		case kParamSens: return kSpecSens;
		default: return kSpecSwitch;
	}
}

// 雑音らしさのしきい値(スペクトルの平らさ、0〜1)
inline double flatnessThreshold (double sensPercent) { return 0.24 - 0.0024 * sensPercent; }

// 画面へ渡す値(SharedState::extra)。画面の 1 フレームの間の最大
//  extra[0]: 区間のレベル(dB)+ kOffset
//  extra[1]: 区間の判定(1 = 声、2 = 息の候補、3 = 下げた)
//  extra[2]: 今下げている量(dB、正の値)
//  extra[3]: 声の大きさの目安(dB)+ kOffset
static constexpr int kExtraLevel = 0;
static constexpr int kExtraState = 1;
static constexpr int kExtraReduce = 2;
static constexpr int kExtraVoiceRef = 3;
static constexpr float kOffset = 150.0f;

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜6 の値を double で
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamReduction;

} // namespace Breath
