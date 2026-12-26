// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Harmony {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0x5221380C, 0xA1DC494C, 0xA448F2DD, 0x14E55172);
static const Steinberg::FUID kControllerUID (0xFD248C49, 0x475E444D, 0xA4E5DBA0, 0x7AE48669);

#define HARMONY_CATEGORY "Fx|Pitch Shift"

//------------------------------------------------------------------------------
// パラメータ
//  ハーモナイザー。歌った声から、キーとスケールに合ったハモりの声(最大 2 つ)を作って重ねる。遅延 = Window(10〜80ms)
//  キーは手動か AutoAdapt から(Key Source)。AutoAdapt を選んでキーが未判定の間は、ハモりを出さない
//  - スケールがメジャー / マイナー / 和声短音階なら、ハモりの音程はスケールの中で数える(3 度上 = スケールで 2 つ上の音)。
//    同じ「3 度上」でも、歌っている音によって長 3 度になったり短 3 度になったりする
//  - 半音すべてなら、決まった半音数で動かす(3 度 = 長 3 度 = 4 半音)
//  - 歌っている音程の揺れ(ビブラート・しゃくり)は、ハモりの声にもそのまま付く
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamKey = 2,       // 0 = C 〜 11 = B
	kParamScale = 3,     // 0 = 半音すべて、1 = メジャー、2 = マイナー(自然的短音階)、3 = 和声短音階
	kParamVoice1 = 4,    // ハモり 1 の音程(kIntervalOff 〜)
	kParamLevel1 = 5,    // ハモり 1 の大きさ(dB)
	kParamPan1 = 6,      // ハモり 1 の左右(-100 = 左 〜 100 = 右)
	kParamVoice2 = 7,
	kParamLevel2 = 8,
	kParamPan2 = 9,
	kParamDry = 10,      // 元の声の大きさ(dB。下限でオフ)
	kParamFormant = 11,  // フォルマントを音程に追従させる割合(%)
	kParamHumanize = 12, // 人間らしさ(%、ハモりの声に小さな遅れと音程の揺れを付ける)
	kParamSensitivity = 13, // これより小さい音は検出しない(dBFS)
	kParamWindow = 14,      // ピッチシフトの窓(ms)= 遅延。長いほど品質が上がり遅延が増える
	kParamKeySource = 15,   // 0 = 手動(キー・スケールのボタン)、1 = AutoAdapt
};
static constexpr int kNumParams = 16;
static constexpr int kNumParamsV1 = 14; // 版 1 の保存データにあるパラメータの数
static constexpr int kVoices = 2;

enum Scale
{
	kScaleChromatic = 0,
	kScaleMajor,
	kScaleMinor,
	kScaleHarmonicMinor, // 足すときは必ず末尾に(保存データは番号)
	kNumScales
};

enum Interval
{
	kIntervalOff = 0,
	kThirdUp,
	kFourthUp,
	kFifthUp,
	kSixthUp,
	kOctaveUp,
	kThirdDown,
	kFourthDown,
	kFifthDown,
	kSixthDown,
	kOctaveDown,
	kNumIntervals
};

// スケールの中で動く段数(上なら正)
inline int intervalSteps (int iv)
{
	static const int steps[kNumIntervals] = {0, 2, 3, 4, 5, 7, -2, -3, -4, -5, -7};
	return iv >= 0 && iv < kNumIntervals ? steps[iv] : 0;
}
// 半音すべてのときの半音数
inline int intervalSemitones (int iv)
{
	static const int st[kNumIntervals] = {0, 4, 5, 7, 9, 12, -4, -5, -7, -9, -12};
	return iv >= 0 && iv < kNumIntervals ? st[iv] : 0;
}
// スケールの音(主音から 0〜11 のビット)
inline unsigned scaleMask (int scale)
{
	switch (scale)
	{
		case kScaleMajor: return 0xAB5; // 0 2 4 5 7 9 11
		case kScaleMinor: return 0x5AD; // 0 2 3 5 7 8 10
		case kScaleHarmonicMinor: return 0x9AD; // 0 2 3 5 7 8 11
		default: return 0xFFF;
	}
}

static constexpr double kDryOffDb = -59.5;

static constexpr Madoi::ParamSpec kSpecKey {0.0, 11.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecScale {0.0, kNumScales - 1.0, 1.0, false};
static constexpr Madoi::ParamSpec kSpecVoice1 {0.0, kNumIntervals - 1.0, kThirdUp, false};
static constexpr Madoi::ParamSpec kSpecVoice2 {0.0, kNumIntervals - 1.0, kFifthUp, false};
// 大きさの初期値は仕様書(1 声目 60%、2 声目 45%)を dB に直したもの
static constexpr Madoi::ParamSpec kSpecLevel1 {-30.0, 6.0, -4.4, false};
static constexpr Madoi::ParamSpec kSpecLevel2 {-30.0, 6.0, -6.9, false};
static constexpr Madoi::ParamSpec kSpecPan1 {-100.0, 100.0, -40.0, false};
static constexpr Madoi::ParamSpec kSpecPan2 {-100.0, 100.0, 40.0, false};
static constexpr Madoi::ParamSpec kSpecDry {-60.0, 0.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecFormant {0.0, 100.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecHumanize {0.0, 100.0, 30.0, false};
static constexpr Madoi::ParamSpec kSpecSens {-70.0, -20.0, -50.0, false};
static constexpr Madoi::ParamSpec kSpecWindow {10.0, 80.0, 30.0, false};
static constexpr double kWindowV1Ms = 22.0; // 版 1(Window が無かった版)の遅延
enum KeySource
{
	kKeyManual = 0,
	kKeyAuto = 1,
};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamKey: return kSpecKey;
		case kParamScale: return kSpecScale;
		case kParamVoice1: return kSpecVoice1;
		case kParamVoice2: return kSpecVoice2;
		case kParamLevel1: return kSpecLevel1;
		case kParamLevel2: return kSpecLevel2;
		case kParamPan1: return kSpecPan1;
		case kParamPan2: return kSpecPan2;
		case kParamDry: return kSpecDry;
		case kParamFormant: return kSpecFormant;
		case kParamHumanize: return kSpecHumanize;
		case kParamSensitivity: return kSpecSens;
		case kParamWindow: return kSpecWindow;
		default: return kSpecSwitch;
	}
}

inline int roundIndex (double plain, int count)
{
	const int i = static_cast<int> (plain + 0.5);
	return i < 0 ? 0 : (i >= count ? count - 1 : i);
}

// 画面へ渡す値(SharedState::extra)。MIDI の番号(小数あり)。声が無ければ 0
static constexpr int kExtraIn = 0;
static constexpr int kExtraVoice1 = 1;
static constexpr int kExtraVoice2 = 2;
// 今使っているキー。0.5 = 未判定、0.75 = 判定不可(AutoAdapt が判定したが確信度不足)、それ以外 = 1 + 主音 + 12 × スケール(+ 100 なら AutoAdapt から)
// (0 は「このフレームには届いていない」)
static constexpr int kExtraKey = 3;
inline float encodeKey (bool valid, int tonic, int scale, bool fromAuto, bool unable = false)
{
	return valid ? static_cast<float> (1 + tonic + 12 * scale + (fromAuto ? 100 : 0)) : (unable ? 0.75f : 0.5f);
}
// Window(ms)→ 遅延(サンプル)
inline int windowToLatency (double ms, double sr)
{
	const double w = ms < 10.0 ? 10.0 : (ms > 80.0 ? 80.0 : ms);
	return static_cast<int> (w * 0.001 * sr + 0.5);
}

// 保存データ
//  2: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜15 の値を double で
//  1: ID 2〜13 まで。読むと Window = 22ms(版 1 の遅延)、Key Source = 手動
static constexpr Steinberg::int32 kStateVersion = 2;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamKey;

} // namespace Harmony
