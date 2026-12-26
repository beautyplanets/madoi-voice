// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "pluginterfaces/base/funknown.h"
#include "pluginterfaces/vst/vsttypes.h"

namespace BendEQ {

// 一度公開したら絶対に変えないこと(ホストはこの ID でプラグインを識別する)
static const Steinberg::FUID kProcessorUID(0x340437EA, 0xEBEB49BF, 0x839586FA, 0x5698DDF0);
static const Steinberg::FUID kControllerUID(0x3DB2E57C, 0xD4944E96, 0xA9F3BA0C, 0x1BEF8E3D);

// VST3 のサブカテゴリ
#define BENDEQ_CATEGORY "Fx|EQ"

enum ParamId : Steinberg::Vst::ParamID
{
	kParamBypass = 0,
	kParamOutputGain = 1,
};

// Controller → Processor にカーブを渡すメッセージ
//  "a" / "b": binary(double の配列。Curve::serialize の形式)、"active": int(0 = A、1 = B)
static constexpr const char* kMsgCurve = "BendEQ.Curve";
static constexpr const char* kAttrCurveA = "a";
static constexpr const char* kAttrCurveB = "b";
static constexpr const char* kAttrActive = "active";

// 保存データの版数(setState / getState)
//  1: bypass
//  2: bypass + カーブ
//  3: bypass + カーブ + 出力ゲイン(double, dB)
//  4: bypass + カーブ A + 出力ゲイン + int8 使用中(0 = A、1 = B)+ カーブ B
//  5: 4 と同じ並びで、各カーブにバンドを追加
static constexpr Steinberg::int32 kStateVersion = 5;

} // namespace BendEQ
