// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace Delay {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kTimeSmoothMs = 100.0;
constexpr double kWetSmoothMs = 20.0;
constexpr double kWobbleMs = 2.0;
constexpr double kWidthStretch = 0.15;

inline double coefFor (double ms, double sr) { return 1.0 - std::exp (-1.0 / (ms * 0.001 * sr)); }

// やわらかいクリップ(±0.8 までそのまま、その先はなだらかに ±1 へ)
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
	while (n < static_cast<uint32_t> ((kMaxDelayMs * (1.0 + kWidthStretch) + kWobbleMs * 2 + 10.0) * 0.001 * sr_))
		n <<= 1;
	mask_ = n - 1;
	for (auto& l : line_)
		l.assign (n, 0.0f);
	ducker_.prepare (sr_);
	setParams (p_);
	reset ();
}

void Dsp::reset ()
{
	for (auto& l : line_)
		std::fill (l.begin (), l.end (), 0.0f);
	writePos_ = 0;
	delay_ = p_.delayMs * 0.001 * sr_;
	for (int c = 0; c < 2; ++c)
		hp_[c] = lp_[c] = Svf ();
	ducker_.reset ();
	wet_ = p_.bypass ? 0.0 : std::pow (10.0, p_.mixDb / 20.0);
	phase1_ = phase2_ = 0.0;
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

double Dsp::tone (int ch, double x)
{
	double lp, hp;
	if (hpOn_)
	{
		hp_[ch].run (x, hpC_.g, hpC_.a1, lp, hp);
		x = hp;
	}
	if (lpOn_)
	{
		lp_[ch].run (x, lpC_.g, lpC_.a1, lp, hp);
		x = lp;
	}
	return x;
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m)
{
	const double cTime = coefFor (kTimeSmoothMs, sr_), cWet = coefFor (kWetSmoothMs, sr_);
	const double target = std::clamp (p_.delayMs, 1.0, kMaxDelayMs) * 0.001 * sr_;
	const double fb = std::clamp (p_.feedback, 0.0, 0.95);
	const double wetT = p_.bypass ? 0.0 : std::pow (10.0, p_.mixDb / 20.0);
	const double w = std::clamp (p_.width, 0.0, 1.0);
	const double wob = std::clamp (p_.wobble, 0.0, 1.0) * kWobbleMs * 0.001 * sr_;
	const double d1 = 2.0 * kPi * 0.6 / sr_, d2 = 2.0 * kPi * 0.37 / sr_;
	const double inv = 1.0 / std::max (1, numChannels);
	const double maxD = static_cast<double> (mask_) - 4.0;
	double eWet = 0.0;
	double duckMax = 0.0;
	bool singing = false;
	ducker_.setParams (p_.bypass ? 0.0 : p_.duckAmount, p_.duckSens, p_.duckRelease);

	for (int i = 0; i < numSamples; ++i)
	{
		const double xl = static_cast<double> (in[0][i]);
		const double xr = numChannels > 1 ? static_cast<double> (in[1][i]) : xl;
		double mono = 0.0;
		for (int c = 0; c < numChannels; ++c)
			mono += static_cast<double> (in[c][i]);
		mono *= inv;

		delay_ += (target - delay_) * cTime;
		wet_ += (wetT - wet_) * cWet;
		phase1_ += d1;
		phase2_ += d2;
		if (phase1_ > 2.0 * kPi)
			phase1_ -= 2.0 * kPi;
		if (phase2_ > 2.0 * kPi)
			phase2_ -= 2.0 * kPi;
		const double modL = wob * (0.6 * std::sin (phase1_) + 0.4 * std::sin (phase2_));
		const double modR = wob * (0.6 * std::sin (phase1_ + 1.9) + 0.4 * std::sin (phase2_ + 0.8));

		double dl = delay_ + modL + wob;
		double dr = delay_ + modR + wob;
		if (!p_.pingPong)
			dr += delay_ * kWidthStretch * w;
		dl = std::clamp (dl, 2.0, maxD);
		dr = std::clamp (dr, 2.0, maxD);
		const double yl = read (line_[0], dl);
		const double yr = read (line_[1], dr);

		double wl, wr; // 線に書く値
		double ol, orr; // エコーの出力
		if (p_.pingPong)
		{
			wl = tone (0, mono + fb * yr);
			wr = tone (1, fb * yl);
			// 広がり: 0 なら左右とも中央、1 なら左右に振り切る
			const double a = 0.5 + 0.5 * w, b = 0.5 - 0.5 * w;
			ol = yl * a + yr * b;
			orr = yr * a + yl * b;
		}
		else
		{
			wl = tone (0, xl + fb * yl);
			wr = tone (1, xr + fb * yr);
			ol = yl;
			orr = yr;
		}
		line_[0][writePos_] = static_cast<float> (softClip (wl));
		line_[1][writePos_] = static_cast<float> (softClip (wr));
		writePos_ = (writePos_ + 1) & mask_;

		// ダッキング(歌っている間だけエコーを下げる。量 0% では 1 のまま)
		const double duckGain = ducker_.tick (mono);
		duckMax = std::max (duckMax, ducker_.duckDb ());
		singing = singing || ducker_.singing ();

		const double g = wet_ * duckGain;
		ol *= g;
		orr *= g;
		if (numChannels >= 2)
		{
			out[0][i] = static_cast<T> (xl + ol);
			out[1][i] = static_cast<T> (xr + orr);
			for (int c = 2; c < numChannels; ++c)
				out[c][i] = in[c][i];
			eWet += 0.5 * (ol * ol + orr * orr);
		}
		else if (numChannels == 1)
		{
			const double o = 0.5 * (ol + orr);
			out[0][i] = static_cast<T> (xl + o);
			eWet += o * o;
		}
	}
	m.duckDb = static_cast<float> (duckMax);
	m.singing = singing;
	const double e = eWet / std::max (1, numSamples);
	m.wetDb = e > 1e-20 ? static_cast<float> (10.0 * std::log10 (e)) : -200.0f;
}

template void Dsp::process<Steinberg::Vst::Sample32> (Steinberg::Vst::Sample32* const*, Steinberg::Vst::Sample32* const*,
                                                       int, int, Meter&);
template void Dsp::process<Steinberg::Vst::Sample64> (Steinberg::Vst::Sample64* const*, Steinberg::Vst::Sample64* const*,
                                                       int, int, Meter&);

} // namespace Delay
