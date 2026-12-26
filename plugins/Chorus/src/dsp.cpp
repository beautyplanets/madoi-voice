// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace Chorus {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kSmoothMs = 50.0;

inline double softClip (double x)
{
	const double a = std::fabs (x);
	if (a <= 0.8)
		return x;
	const double y = 0.8 + 0.2 * std::tanh ((a - 0.8) / 0.2);
	return x < 0 ? -y : y;
}
} // namespace

void Dsp::Coef::set (double hz, double sr)
{
	const double f = std::clamp (hz, 10.0, sr * 0.45);
	g = std::tan (kPi * f / sr);
	a1 = 1.0 / (1.0 + g * (g + 1.41421356237309505));
}

void Dsp::prepare (double sampleRate)
{
	sr_ = sampleRate > 0 ? sampleRate : 48000.0;
	uint32_t n = 1;
	while (n < static_cast<uint32_t> ((kMaxDelayMs + 5.0) * 0.001 * sr_))
		n <<= 1;
	mask_ = n - 1;
	for (auto& l : line_)
		l.assign (n, 0.0f);
	setParams (p_);
	reset ();
}

void Dsp::reset ()
{
	for (auto& l : line_)
		std::fill (l.begin (), l.end (), 0.0f);
	writePos_ = 0;
	phase_ = 0.0;
	delayMs_ = p_.delayMs;
	depth_ = p_.depth;
	mix_ = p_.bypass ? 0.0 : p_.mix;
	fb_ = p_.feedback;
	const int nv = p_.mode == kModeFlanger ? 1 : std::clamp (p_.voices, 1, kMaxVoices);
	for (int v = 0; v < kMaxVoices; ++v)
		voiceGain_[v] = v < nv ? 1.0 : 0.0;
	for (int c = 0; c < 2; ++c)
	{
		hp_[c] = lp_[c] = Svf ();
		fbSample_[c] = 0.0;
	}
}

void Dsp::setParams (const Params& p)
{
	p_ = p;
	hpOn_ = p_.lowCut > kLowCutOff;
	lpOn_ = p_.highCut < kHighCutOff;
	hpC_.set (p_.lowCut, sr_);
	lpC_.set (p_.highCut, sr_);
}

double Dsp::read (const std::vector<float>& b, double d) const
{
	const double rp = static_cast<double> (writePos_) - d;
	const double fl = std::floor (rp);
	const double t = rp - fl;
	const uint32_t i = static_cast<uint32_t> (static_cast<int64_t> (fl)) & mask_;
	const double y0 = b[(i - 1) & mask_], y1 = b[i], y2 = b[(i + 1) & mask_], y3 = b[(i + 2) & mask_];
	const double c1 = 0.5 * (y2 - y0);
	const double c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3;
	const double c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
	return ((c3 * t + c2) * t + c1) * t + y1;
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m)
{
	const double cs = 1.0 - std::exp (-1.0 / (kSmoothMs * 0.001 * sr_));
	const double mixT = p_.bypass ? 0.0 : std::clamp (p_.mix, 0.0, 1.0);
	const double depthT = std::clamp (p_.depth, 0.0, 1.0);
	const double fbT = std::clamp (p_.feedback, -0.95, 0.95);
	const double delayT = std::clamp (p_.delayMs, kSpecDelay.min, kSpecDelay.max);
	const int nv = p_.mode == kModeFlanger ? 1 : std::clamp (p_.voices, 1, kMaxVoices);
	const double dPhase = std::clamp (p_.rateHz, 0.01, 20.0) / sr_;
	const double rightOffset = std::clamp (p_.width, 0.0, 1.0) * 0.5;
	const double maxD = static_cast<double> (mask_) - 4.0;
	double eWet = 0.0;

	for (int i = 0; i < numSamples; ++i)
	{
		const double xl = static_cast<double> (in[0][i]);
		const double xr = numChannels > 1 ? static_cast<double> (in[1][i]) : xl;
		delayMs_ += (delayT - delayMs_) * cs;
		depth_ += (depthT - depth_) * cs;
		mix_ += (mixT - mix_) * cs;
		fb_ += (fbT - fb_) * cs;
		for (int v = 0; v < kMaxVoices; ++v)
			voiceGain_[v] += ((v < nv ? 1.0 : 0.0) - voiceGain_[v]) * cs;
		phase_ += dPhase;
		if (phase_ >= 1.0)
			phase_ -= 1.0;

		// 書き込み(繰り返しを足す)
		line_[0][writePos_] = static_cast<float> (softClip (xl + fb_ * fbSample_[0]));
		line_[1][writePos_] = static_cast<float> (softClip (xr + fb_ * fbSample_[1]));

		double wet[2] = {0.0, 0.0};
		double norm = 0.0;
		for (int v = 0; v < kMaxVoices; ++v)
		{
			const double g = voiceGain_[v];
			if (g < 1e-4)
				continue;
			norm += g * g;
			for (int c = 0; c < 2; ++c)
			{
				const double ph = phase_ + static_cast<double> (v) / nv + (c == 1 ? rightOffset : 0.0);
				const double ms = delayAt (p_.mode, delayMs_, depth_, ph);
				const double d = std::clamp (ms * 0.001 * sr_, 1.0, maxD);
				const double y = read (line_[c], d);
				wet[c] += g * y;
				if (v == 0)
					fbSample_[c] = y;
			}
		}
		writePos_ = (writePos_ + 1) & mask_;
		const double inv = norm > 0.0 ? 1.0 / std::sqrt (norm) : 0.0;
		for (int c = 0; c < 2; ++c)
		{
			double w = wet[c] * inv;
			double lp, hp;
			if (hpOn_)
			{
				hp_[c].run (w, hpC_.g, hpC_.a1, lp, hp);
				w = hp;
			}
			if (lpOn_)
			{
				lp_[c].run (w, lpC_.g, lpC_.a1, lp, hp);
				w = lp;
			}
			wet[c] = w;
		}
		const double dl = xl * (1.0 - mix_) + wet[0] * mix_;
		const double dr = xr * (1.0 - mix_) + wet[1] * mix_;
		if (numChannels >= 2)
		{
			out[0][i] = static_cast<T> (dl);
			out[1][i] = static_cast<T> (dr);
			for (int c = 2; c < numChannels; ++c)
				out[c][i] = in[c][i];
		}
		else if (numChannels == 1)
			out[0][i] = static_cast<T> (0.5 * (dl + dr));
		eWet += 0.5 * (wet[0] * wet[0] + wet[1] * wet[1]) * mix_ * mix_;
	}
	m.phase = static_cast<float> (phase_);
	const double e = eWet / std::max (1, numSamples);
	m.wetDb = e > 1e-20 ? static_cast<float> (10.0 * std::log10 (e)) : -200.0f;
}

template void Dsp::process<Steinberg::Vst::Sample32> (Steinberg::Vst::Sample32* const*, Steinberg::Vst::Sample32* const*,
                                                       int, int, Meter&);
template void Dsp::process<Steinberg::Vst::Sample64> (Steinberg::Vst::Sample64* const*, Steinberg::Vst::Sample64* const*,
                                                       int, int, Meter&);

} // namespace Chorus
