// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "mappedparam.h"

#include "util.h"

#include <cstdio>
#include <cwchar>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace Madoi {

MappedParameter::MappedParameter (const TChar* title, ParamID id, const ParamSpec& spec, const TChar* units,
                                  int precision, ParamFormat format, int32 flags)
: Parameter (title, id, units, spec.defNormalized (), 0, flags), spec_ (spec), format_ (format)
{
	setPrecision (precision);
	if (units)
	{
		size_t i = 0;
		for (; units[i] && i + 1 < 16; ++i)
			units_[i] = static_cast<wchar_t> (units[i]);
		units_[i] = 0;
	}
}

void MappedParameter::format (double plain, wchar_t* buf, size_t size) const
{
	if (format_ == ParamFormat::Freq)
	{
		formatFreq (buf, size, plain);
		return;
	}
	if (units_[0])
		swprintf (buf, size, L"%.*f %ls", static_cast<int> (getPrecision ()), plain, units_);
	else
		swprintf (buf, size, L"%.*f", static_cast<int> (getPrecision ()), plain);
}

void MappedParameter::toString (ParamValue valueNormalized, String128 string) const
{
	// ホストには単位を別に渡しているので、数字だけ返す(周波数は kHz 表記も含める)
	wchar_t buf[128];
	if (format_ == ParamFormat::Freq)
		formatFreq (buf, 128, spec_.toPlain (valueNormalized));
	else
		swprintf (buf, 128, L"%.*f", static_cast<int> (getPrecision ()), spec_.toPlain (valueNormalized));
	int i = 0;
	for (; buf[i] && i < 127; ++i)
		string[i] = static_cast<TChar> (buf[i]);
	string[i] = 0;
}

bool MappedParameter::fromString (const TChar* string, ParamValue& valueNormalized) const
{
	if (!string)
		return false;
	wchar_t buf[128];
	int i = 0;
	for (; string[i] && i < 127; ++i)
		buf[i] = static_cast<wchar_t> (string[i]);
	buf[i] = 0;
	double v = 0.0;
	const bool ok = format_ == ParamFormat::Freq ? parseFrequency (buf, spec_.min, spec_.max, v)
	                                             : parseNumber (buf, spec_.min, spec_.max, v);
	if (ok)
		valueNormalized = spec_.toNormalized (v);
	return ok;
}

ParamValue MappedParameter::toPlain (ParamValue valueNormalized) const
{
	return spec_.toPlain (valueNormalized);
}

ParamValue MappedParameter::toNormalized (ParamValue plainValue) const
{
	return spec_.toNormalized (plainValue);
}

} // namespace Madoi
