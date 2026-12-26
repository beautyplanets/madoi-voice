// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include "public.sdk/source/vst/vstparameters.h"

namespace Madoi {

// 表示の形式
enum class ParamFormat
{
	Number, // 小数点以下 precision 桁 + 単位
	Freq,   // "440 Hz" / "6.50 kHz"
};

//------------------------------------------------------------------------------
// ParamSpec の範囲・対応(直線 / 対数)を持つ連続値パラメータ(Controller 側)
//------------------------------------------------------------------------------
class MappedParameter : public Steinberg::Vst::Parameter
{
public:
	MappedParameter (const Steinberg::Vst::TChar* title, Steinberg::Vst::ParamID id, const ParamSpec& spec,
	                 const Steinberg::Vst::TChar* units, int precision, ParamFormat format = ParamFormat::Number,
	                 Steinberg::int32 flags = Steinberg::Vst::ParameterInfo::kCanAutomate);

	void toString (Steinberg::Vst::ParamValue valueNormalized, Steinberg::Vst::String128 string) const override;
	bool fromString (const Steinberg::Vst::TChar* string, Steinberg::Vst::ParamValue& valueNormalized) const override;
	Steinberg::Vst::ParamValue toPlain (Steinberg::Vst::ParamValue valueNormalized) const override;
	Steinberg::Vst::ParamValue toNormalized (Steinberg::Vst::ParamValue plainValue) const override;

	const ParamSpec& spec () const { return spec_; }

	// 画面用: 値の文字列(単位付き)
	void format (double plain, wchar_t* buf, size_t size) const;

private:
	ParamSpec spec_;
	ParamFormat format_;
	wchar_t units_[16] {};
};

} // namespace Madoi
