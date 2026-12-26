// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Tune {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0xFCB8E527, 0xDA0A4DBE, 0xBBFB173C, 0x11B68BED);
static const Steinberg::FUID kControllerUID (0x8D9AEBB1, 0x41FB4CB9, 0x8DE63F03, 0x8C738AB1);

#define TUNE_CATEGORY "Fx|Pitch Shift"

//------------------------------------------------------------------------------
// パラメータ
//  歌の音程を測り、キーとスケールの中のいちばん近い音へ寄せる(遅延 約 11ms)
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamKey = 2,         // 0 = C 〜 11 = B
	kParamScale = 3,       // kScaleChromatic 〜
	kParamRetune = 4,      // 寄せる速さ(ms。0 = すぐ)
	kParamAmount = 5,      // 寄せる強さ(%)
	kParamRef = 6,         // 基準の A4(Hz)
	kParamSensitivity = 7, // これより小さい音は検出しない(dBFS)
	kParamKeySource = 8,   // 0 = 手動(キー・スケールのボタン)、1 = AutoAdapt
};
static constexpr int kNumParams = 9;
static constexpr int kNumParamsV1 = 8; // 版 1 の保存データにあるパラメータの数

// キーの出所
//  AutoAdapt: キーとスケール(メジャー / マイナー)を AutoAdapt から受け取る(common/src/autoadaptlink.h)。
//  未判定の間は「半音すべて」で補正する(間違ったスケールの音へ寄せないため)
//  ペンタトニックは AutoAdapt からは来ないので、使うときは手動にする
enum KeySource
{
	kKeyManual = 0,
	kKeyAuto = 1,
};

enum Scale
{
	kScaleChromatic = 0,
	kScaleMajor,
	kScaleMinor,
	kScaleMajorPenta,
	kScaleMinorPenta,
	kNumScales
};

static constexpr Madoi::ParamSpec kSpecKey {0.0, 11.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecScale {0.0, kNumScales - 1.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecRetune {0.0, 400.0, 40.0, false};
static constexpr Madoi::ParamSpec kSpecAmount {0.0, 100.0, 100.0, false};
static constexpr Madoi::ParamSpec kSpecRef {415.0, 466.0, 440.0, false};
static constexpr Madoi::ParamSpec kSpecSens {-70.0, -20.0, -50.0, false};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamKey: return kSpecKey;
		case kParamScale: return kSpecScale;
		case kParamRetune: return kSpecRetune;
		case kParamAmount: return kSpecAmount;
		case kParamRef: return kSpecRef;
		case kParamSensitivity: return kSpecSens;
		default: return kSpecSwitch;
	}
}

inline int roundIndex (double plain, int count)
{
	const int i = static_cast<int> (plain + 0.5);
	return i < 0 ? 0 : (i >= count ? count - 1 : i);
}

// スケールの音(キーからの半音、ビット 0〜11)
inline unsigned scaleMask (int scale)
{
	switch (scale)
	{
		case kScaleMajor: return 0xAB5;      // 0 2 4 5 7 9 11
		case kScaleMinor: return 0x5AD;      // 0 2 3 5 7 8 10
		case kScaleMajorPenta: return 0x295; // 0 2 4 7 9
		case kScaleMinorPenta: return 0x4A9; // 0 3 5 7 10
		default: return 0xFFF;
	}
}

// 画面へ渡す値(SharedState::extra)。画面の 1 フレームの間の最大
//  extra[0]: 入力の音程(MIDI ノート番号)。無声なら 0
//  extra[1]: 直した後の音程
//  extra[2]: 寄せる先の音
//  extra[3]: 補正量の大きさ(セント、絶対値)
static constexpr int kExtraIn = 0;
static constexpr int kExtraOut = 1;
static constexpr int kExtraTarget = 2;
static constexpr int kExtraCents = 3;
// 今使っているキー。0.5 = AutoAdapt で未判定、0.75 = AutoAdapt で判定不可、それ以外 = 1 + 主音 + 12 × スケール(+ 100 なら AutoAdapt から)
// (0 は「このフレームには届いていない」)
static constexpr int kExtraKey = 4;
inline float encodeKey (bool valid, int tonic, int scale, bool fromAuto, bool unable = false)
{
	return valid ? static_cast<float> (1 + tonic + 12 * scale + (fromAuto ? 100 : 0)) : (unable ? 0.75f : 0.5f);
}

// 保存データ
//  2: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜8 の値を double で
//  1: ID 2〜7 まで。読むとキーの出所 = 手動
static constexpr Steinberg::int32 kStateVersion = 2;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamKey;

} // namespace Tune
