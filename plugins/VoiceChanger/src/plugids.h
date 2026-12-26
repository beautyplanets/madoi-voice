// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace VoiceChanger {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0xB02A7C25, 0xE2D44AB1, 0x97D22C46, 0x930ACBEF);
static const Steinberg::FUID kControllerUID (0xDA980F22, 0x6A0444FA, 0x9EC6F2AC, 0x50164AEE);

#define VOICECHANGER_CATEGORY "Fx|Pitch Shift"

//------------------------------------------------------------------------------
// パラメータ
//  WORLD(分析合成)で、ピッチとフォルマントを別々に動かす。女声寄り・キャラ声向け。
//  遅延は約 0.28 秒(配信でモニターしない前提。OBS の同期オフセットで映像を合わせる)
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamPitch = 2,      // ピッチ(半音)
	kParamFormant = 3,    // フォルマント(倍)
	kParamLift = 4,       // きしみ声の持ち上げ(%、低い区間を中央値に寄せる強さ)
	kParamH1 = 5,         // 変換後の H1(dB)
	kParamH2 = 6,         // 変換後の H2(dB)
	kParamLowShelf = 7,   // 胸声(400Hz 以下、dB)
	kParamHighShelf = 8,  // 高域(3kHz 以上、dB)
	kParamBreath = 9,     // 息(dB)
	kParamHpf = 10,       // 低域カット(変換後の F0 に対する比)
	kParamMix = 11,       // 変換後の音の割合(%)
};
static constexpr int kNumParams = 12;

static constexpr Madoi::ParamSpec kSpecPitch {0.0, 24.0, 16.0, false};
static constexpr Madoi::ParamSpec kSpecFormant {0.80, 1.40, 1.10, false};
static constexpr Madoi::ParamSpec kSpecLift {0.0, 100.0, 50.0, false};
static constexpr Madoi::ParamSpec kSpecH1 {-6.0, 12.0, 3.0, false};
static constexpr Madoi::ParamSpec kSpecH2 {-12.0, 6.0, -4.0, false};
static constexpr Madoi::ParamSpec kSpecLowShelf {-12.0, 6.0, -3.0, false};
static constexpr Madoi::ParamSpec kSpecHighShelf {-12.0, 6.0, -4.0, false};
static constexpr Madoi::ParamSpec kSpecBreath {-60.0, -10.0, -30.0, false};
static constexpr Madoi::ParamSpec kSpecHpf {0.30, 1.00, 0.70, false};
static constexpr Madoi::ParamSpec kSpecMix {0.0, 100.0, 100.0, false};

inline bool isSwitch (Steinberg::Vst::ParamID) { return false; }

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamPitch: return kSpecPitch;
		case kParamFormant: return kSpecFormant;
		case kParamLift: return kSpecLift;
		case kParamH1: return kSpecH1;
		case kParamH2: return kSpecH2;
		case kParamLowShelf: return kSpecLowShelf;
		case kParamHighShelf: return kSpecHighShelf;
		case kParamBreath: return kSpecBreath;
		case kParamHpf: return kSpecHpf;
		default: return kSpecMix;
	}
}

// 保存データ
//  1: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜11 の値を double で
static constexpr Steinberg::int32 kStateVersion = 1;
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamPitch;

// 画面に渡す値(SharedState::extra の番号)
enum SharedExtra
{
	kExtraInF0 = 0,  // 入力の F0(Hz、無声は 0)
	kExtraOutF0 = 1, // 変換後の F0(Hz)
};

} // namespace VoiceChanger
