// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace AutoAdapt {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0x5A1C7E93, 0x2D4B4F6A, 0x8E31B7C5, 0x0F92D46E);
static const Steinberg::FUID kControllerUID (0xB7E40C21, 0x6F3A4D95, 0xA2C81E57, 0x3D69F0B4);

#define AUTOADAPT_CATEGORY "Fx|Analyzer"

//------------------------------------------------------------------------------
// パラメータ
//  伴奏(BGM)のソースに入れて、曲のキー(主音 + メジャー / マイナー)を判定し、
//  共有メモリ "Local\MadoiAutoAdapt" で Tune / Harmony へ渡す。音は加工しない(遅延 0)
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamMode = 2,         // 0 = Auto(判定して自動で適用)、1 = Manual(判定を表示するだけ。適用は確定ボタンで)
	kParamAnalysisTime = 3, // 最初に判定するまでに聴く長さ(秒)。確信度が足りなければ 30 秒まで聴き続ける
	kParamThreshold = 4,    // 自動で適用する確信度の下限(%)
	kParamManualKey = 5,    // 手動で確定したキー。0 = なし、1〜24 = 1 + 主音 + 12 × (0 = メジャー、1 = マイナー)
	kParamReanalyze = 6,    // 再判定。値が変わるたび(0 → 1、1 → 0)に、その時点から判定し直す
};
static constexpr int kNumParams = 7;

enum Mode
{
	kModeAuto = 0,
	kModeManual = 1,
};

static constexpr Madoi::ParamSpec kSpecAnalysisTime {2.0, 10.0, 5.0, false};
static constexpr Madoi::ParamSpec kSpecThreshold {0.0, 100.0, 85.0, false};
static constexpr Madoi::ParamSpec kSpecManualKey {0.0, 24.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamAnalysisTime: return kSpecAnalysisTime;
		case kParamThreshold: return kSpecThreshold;
		case kParamManualKey: return kSpecManualKey;
		default: return kSpecSwitch;
	}
}

// 画面へ渡す値(SharedState::extra)。0 = このフレームには届いていない
//  extra[0]: 1 + 状態(Status)
//  extra[1]: 判定したキー 1 + 主音 + 12 × モード(まだ無ければ 0.5)
//  extra[2]: 1 + 確信度(%)
//  extra[3]: 1 + 分析の進み具合(%)
//  extra[4]: 渡しているキー 1 + 主音 + 12 × モード + 100 × 有効状態(1 = 自動、2 = 手動確定)。渡していなければ 0.5
//  extra[5]: 入力のレベル(dBFS)+ 150
static constexpr int kExtraStatus = 0;
static constexpr int kExtraDetected = 1;
static constexpr int kExtraConf = 2;
static constexpr int kExtraProgress = 3;
static constexpr int kExtraApplied = 4;
static constexpr int kExtraLevel = 5;
static constexpr float kOffset = 150.0f;

enum Status
{
	kStatusWaiting = 0,   // 曲(音)を待っている
	kStatusAnalyzing = 1, // 分析中
	kStatusApplied = 2,   // 判定して自動で適用中
	kStatusLowConf = 3,   // 判定したが確信度がしきい値未満で、適用していない(30 秒までは聴き続ける)
	kStatusShowOnly = 4,  // Manual: 判定を表示しているだけ
	kStatusManual = 5,    // 手動で確定したキーを渡している
	kStatusBypass = 6,
	kStatusOtherOwner = 7, // ほかの AutoAdapt が受け手へ渡しているため、こちらは渡していない(先勝ち。AutoAdapt 仕様 v0.6)
};

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜6 の値を double で
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamMode;

inline int encodeKey (int tonic, int mode) { return 1 + tonic + 12 * mode; }
inline bool decodeKey (int code, int& tonic, int& mode)
{
	if (code < 1 || code > 24)
		return false;
	tonic = (code - 1) % 12;
	mode = (code - 1) / 12;
	return true;
}

} // namespace AutoAdapt
