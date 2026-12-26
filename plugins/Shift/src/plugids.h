// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Shift {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0x128AEB27, 0x6B064BF4, 0x97EFE8B7, 0x6809AFBD);
static const Steinberg::FUID kControllerUID (0x31134AB0, 0x5C3142A8, 0x96F5682F, 0x49D9FF4D);

#define SHIFT_CATEGORY "Fx|Pitch Shift"

//------------------------------------------------------------------------------
// パラメータ
//  歌の音程を、半音単位(+ セント)で上下に動かす(オクターバー・ハモり用)。遅延 約 22ms
//  声の性格(フォルマント)は、既定では元のまま。追従させるとヘリウム声・太い声になる
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamSemitones = 2,   // 動かす量(半音、整数に丸める)
	kParamFine = 3,        // 細かい調整(セント)
	kParamFormant = 4,     // フォルマントを音程に追従させる割合(%)。0 = 声の性格はそのまま
	kParamMix = 5,         // 動かした声の割合(%)。100 = 動かした声だけ、50 = 元の声と半々
	kParamSensitivity = 6, // これより小さい音は検出しない(dBFS)
};
static constexpr int kNumParams = 7;

static constexpr Madoi::ParamSpec kSpecSemitones {-24.0, 24.0, 12.0, false};
static constexpr Madoi::ParamSpec kSpecFine {-100.0, 100.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecFormant {0.0, 100.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecMix {0.0, 100.0, 100.0, false};
static constexpr Madoi::ParamSpec kSpecSens {-70.0, -20.0, -50.0, false};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamSemitones: return kSpecSemitones;
		case kParamFine: return kSpecFine;
		case kParamFormant: return kSpecFormant;
		case kParamMix: return kSpecMix;
		case kParamSensitivity: return kSpecSens;
		default: return kSpecSwitch;
	}
}

inline int semitonesOf (double plain)
{
	return static_cast<int> (plain < 0 ? plain - 0.5 : plain + 0.5);
}

// 画面へ渡す値(SharedState::extra)。画面の 1 フレームの間の最大
//  extra[0]: 入力の音程(MIDI ノート番号)。無声なら 0
//  extra[1]: 動かした後の音程
static constexpr int kExtraIn = 0;
static constexpr int kExtraOut = 1;

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜6 の値を double で
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamSemitones;

} // namespace Shift
