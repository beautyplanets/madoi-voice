// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "ducker.h"
#include "paramspec.h"

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace Delay {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID (0x8FDEFD33, 0x4FAE45F3, 0x921E49D0, 0x94AF11E6);
static const Steinberg::FUID kControllerUID (0x866F9A06, 0x871E4D9F, 0xB54B3646, 0x88C19D82);

#define DELAY_CATEGORY "Fx|Delay"

//------------------------------------------------------------------------------
// パラメータ
//  歌枠用のディレイ(エコー)。遅延なし(元の声はそのまま)
//  - 時間は ms か、BPM と音符で決める(OBS にはテンポが無いので、BPM は自分で入れる)
//  - ピンポン(左右交互)、繰り返すたびに低域・高域を削る、声が出ている間は小さくする(ダッキング)
//------------------------------------------------------------------------------
enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
	kParamTime = 2,     // 遅れ(ms)。音符が「ms」のとき使う
	kParamNote = 3,     // 音符(kNoteMs = ms で指定)
	kParamBpm = 4,      // テンポ
	kParamFeedback = 5, // 繰り返しの量(%)
	kParamMix = 6,      // エコーの大きさ(dB)
	kParamPingPong = 7, // 左右交互
	kParamWidth = 8,    // 広がり(%)
	kParamLowCut = 9,   // エコーの低域カット(Hz)
	kParamHighCut = 10, // エコーの高域カット(Hz)
	kParamDuckAmount = 11,  // ダッキング: 歌っている間にエコーを下げる量(%、100% で 12dB)。0 で何もしない
	                        //  (版 1 ではここが「下げる量(dB)」だった。読むときに % へ直す)
	kParamWobble = 12,  // テープのような揺れ(%)
	kParamDuckSens = 13,    // ダッキング: 歌っているかの判定の敏感さ(%)
	kParamDuckRelease = 14, // ダッキング: 歌い終わってから戻る時間(ms)
};
static constexpr int kNumParams = 15;
static constexpr int kNumParamsV1 = 13; // 版 1 の保存データにあるパラメータの数

enum Note
{
	kNoteMs = 0,
	kNoteHalf,         // 2 分
	kNoteQuarterDot,   // 付点 4 分
	kNoteQuarter,      // 4 分
	kNoteEighthDot,    // 付点 8 分
	kNoteQuarterTrip,  // 4 分 3 連
	kNoteEighth,       // 8 分
	kNoteSixteenth,    // 16 分
	kNumNotes
};

// 4 分音符に対する長さ
inline double noteBeats (int note)
{
	static const double beats[kNumNotes] = {0.0, 2.0, 1.5, 1.0, 0.75, 2.0 / 3.0, 0.5, 0.25};
	return note >= 0 && note < kNumNotes ? beats[note] : 0.0;
}

static constexpr Madoi::ParamSpec kSpecTime {10.0, 2000.0, 350.0, true};
static constexpr Madoi::ParamSpec kSpecNote {0.0, kNumNotes - 1.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecBpm {60.0, 200.0, 120.0, false};
static constexpr Madoi::ParamSpec kSpecFeedback {0.0, 95.0, 35.0, false};
static constexpr Madoi::ParamSpec kSpecMix {-40.0, 0.0, -10.0, false};
static constexpr Madoi::ParamSpec kSpecWidth {0.0, 100.0, 60.0, false};
static constexpr Madoi::ParamSpec kSpecLowCut {20.0, 2000.0, 250.0, true};
static constexpr Madoi::ParamSpec kSpecHighCut {1000.0, 20000.0, 6000.0, true};
static constexpr Madoi::ParamSpec kSpecWobble {0.0, 100.0, 0.0, false};
static constexpr Madoi::ParamSpec kSpecSwitch {0.0, 1.0, 0.0, false};

static constexpr double kLowCutOff = 20.5;     // これ以下はオフ
static constexpr double kHighCutOff = 19500.0; // これ以上はオフ
static constexpr double kMaxDelayMs = 2500.0;

inline const Madoi::ParamSpec& specOf (Steinberg::Vst::ParamID id)
{
	switch (id)
	{
		case kParamTime: return kSpecTime;
		case kParamNote: return kSpecNote;
		case kParamBpm: return kSpecBpm;
		case kParamFeedback: return kSpecFeedback;
		case kParamMix: return kSpecMix;
		case kParamWidth: return kSpecWidth;
		case kParamLowCut: return kSpecLowCut;
		case kParamHighCut: return kSpecHighCut;
		case kParamDuckAmount: return Madoi::kSpecDuckAmount;
		case kParamDuckSens: return Madoi::kSpecDuckSens;
		case kParamDuckRelease: return Madoi::kSpecDuckRelease;
		case kParamWobble: return kSpecWobble;
		default: return kSpecSwitch;
	}
}

inline int roundIndex (double plain, int count)
{
	const int i = static_cast<int> (plain + 0.5);
	return i < 0 ? 0 : (i >= count ? count - 1 : i);
}

// 実際の遅れ(ms)
inline double delayMsOf (double timeMs, int note, double bpm)
{
	if (note == kNoteMs || bpm <= 0.0)
		return timeMs;
	const double ms = 60000.0 / bpm * noteBeats (note);
	return ms > kMaxDelayMs ? kMaxDelayMs : ms;
}

// 画面へ渡す値(SharedState::extra)。画面の 1 フレームの間の最大
//  extra[0]: ダッキングで下げている量(dB、正の値)
//  extra[1]: エコーの出力レベル(dB)+ kOffset
//  extra[2]: 歌っていると判定していれば 1
static constexpr int kExtraDuck = 0;
static constexpr int kExtraWet = 1;
static constexpr int kExtraSinging = 2;
static constexpr float kOffset = 100.0f;

// 保存データ
//  2: int32 版数, int8 bypass, double 出力ゲイン dB, 以下 ID 2〜14 の値を double で
//  1: ID 2〜12 まで。ID 11 は「下げる量(dB、0〜30)」。読むときに 12dB = 100% として % へ直す
static constexpr Steinberg::int32 kStateVersion = 2;
// 版 1 のダッキング(dB)を、今のダッキングの量(%)へ
inline double duckDbToAmount (double db) { return std::clamp (db / Madoi::kDuckMaxDb * 100.0, 0.0, 100.0); }
static constexpr Steinberg::Vst::ParamID kFirstSavedParam = kParamTime;

} // namespace Delay
