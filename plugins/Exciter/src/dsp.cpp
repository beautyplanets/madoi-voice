// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace Exciter {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kSmoothMs = 20.0;
constexpr double kEnvAttackMs = 0.5, kEnvReleaseMs = 15.0;
constexpr double kSibAttackMs = 1.0, kSibReleaseMs = 40.0;
constexpr double kGuardStartDb = -12.0, kGuardFullDb = -3.0;
constexpr double kGuardAttackMs = 2.0, kGuardReleaseMs = 60.0;

inline double coefFor (double ms, double sr) { return 1.0 - std::exp (-1.0 / (ms * 0.001 * sr)); }
} // namespace

Dsp::Biquad Dsp::highpass (double hz, double sr)
{
	const double w = 2.0 * kPi * std::clamp (hz, 10.0, sr * 0.45) / sr;
	const double c = std::cos (w), al = std::sin (w) / (2.0 * 0.70710678118654752);
	const double a0 = 1.0 + al;
	Biquad b;
	b.b0 = (1.0 + c) * 0.5 / a0;
	b.b1 = -(1.0 + c) / a0;
	b.b2 = b.b0;
	b.a1 = -2.0 * c / a0;
	b.a2 = (1.0 - al) / a0;
	return b;
}

Dsp::Biquad Dsp::lowpass (double hz, double sr)
{
	const double w = 2.0 * kPi * std::clamp (hz, 10.0, sr * 0.45) / sr;
	const double c = std::cos (w), al = std::sin (w) / (2.0 * 0.70710678118654752);
	const double a0 = 1.0 + al;
	Biquad b;
	b.b0 = (1.0 - c) * 0.5 / a0;
	b.b1 = (1.0 - c) / a0;
	b.b2 = b.b0;
	b.a1 = -2.0 * c / a0;
	b.a2 = (1.0 - al) / a0;
	return b;
}

Dsp::Biquad Dsp::highShelf (double hz, double gainDb, double sr)
{
	// RBJ のシェルフ(S = 1)
	const double A = std::pow (10.0, gainDb / 40.0);
	const double w = 2.0 * kPi * std::clamp (hz, 10.0, sr * 0.45) / sr;
	const double c = std::cos (w), s = std::sin (w);
	const double al = s / 2.0 * std::sqrt (2.0);
	const double sq = 2.0 * std::sqrt (A) * al;
	const double a0 = (A + 1) - (A - 1) * c + sq;
	Biquad b;
	b.b0 = A * ((A + 1) + (A - 1) * c + sq) / a0;
	b.b1 = -2 * A * ((A - 1) + (A + 1) * c) / a0;
	b.b2 = A * ((A + 1) + (A - 1) * c - sq) / a0;
	b.a1 = 2 * ((A - 1) - (A + 1) * c) / a0;
	b.a2 = ((A + 1) - (A - 1) * c - sq) / a0;
	return b;
}

double Dsp::shelfDb (double hz, double freq, double gainDb, double sampleRate)
{
	if (gainDb <= 0.0)
		return 0.0;
	const Biquad b = highShelf (freq, gainDb, sampleRate);
	const double w = 2.0 * kPi * std::min (hz, sampleRate * 0.4999) / sampleRate;
	// |H(e^jw)|
	const double cr = std::cos (w), ci = -std::sin (w), c2r = std::cos (2 * w), c2i = -std::sin (2 * w);
	const double nr = b.b0 + b.b1 * cr + b.b2 * c2r, ni = b.b1 * ci + b.b2 * c2i;
	const double dr = 1.0 + b.a1 * cr + b.a2 * c2r, di = b.a1 * ci + b.a2 * c2i;
	const double mag2 = (nr * nr + ni * ni) / std::max (1e-30, dr * dr + di * di);
	return 10.0 * std::log10 (std::max (1e-30, mag2));
}

void Dsp::prepare (double sampleRate)
{
	sr_ = sampleRate > 0 ? sampleRate : 48000.0;
	sibHp_ = highpass (5000.0, sr_);
	srcLp_ = lowpass (sourceTopHz (sr_), sr_);
	shelfDbSet_ = -1.0;
	srcHp_ = Biquad (); // サンプルレートが変わったので作り直す
	setParams (p_);
	reset ();
}

void Dsp::reset ()
{
	for (auto& c : ch_)
		c = Channel ();
	sibHp_s_ = State ();
	sibEnv_ = fullEnv_ = 0.0;
	guardGain_ = 1.0;
	amount_ = p_.bypass ? 0.0 : p_.amount;
	airDb_ = p_.bypass ? 0.0 : p_.airDb;
	updateShelf (airDb_);
}

void Dsp::setParams (const Params& p)
{
	const bool freqChanged = p.freq != p_.freq || srcHp_.b0 == 1.0;
	p_ = p;
	if (freqChanged)
	{
		const double f = std::min (p_.freq, sourceTopHz (sr_) * 0.8);
		srcHp_ = highpass (f, sr_);
		harmHp_ = highpass (f, sr_);
	}
	shelfDbSet_ = -1.0; // 周波数が変わったかもしれない
}

void Dsp::updateShelf (double gainDb)
{
	if (std::fabs (gainDb - shelfDbSet_) < 0.01)
		return;
	shelf_ = highShelf (p_.airFreq, gainDb, sr_);
	shelfDbSet_ = gainDb;
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m)
{
	const int nc = std::min (numChannels, kMaxChannels);
	const double cS = coefFor (kSmoothMs, sr_);
	const double cEA = coefFor (kEnvAttackMs, sr_), cER = coefFor (kEnvReleaseMs, sr_);
	const double cSA = coefFor (kSibAttackMs, sr_), cSR = coefFor (kSibReleaseMs, sr_);
	const double cGA = coefFor (kGuardAttackMs, sr_), cGR = coefFor (kGuardReleaseMs, sr_);
	const double amountT = p_.bypass ? 0.0 : std::clamp (p_.amount, 0.0, 1.0);
	const double airT = p_.bypass ? 0.0 : std::clamp (p_.airDb, 0.0, kSpecAir.max);
	const double w3 = std::clamp (p_.character, 0.0, 1.0), w2 = 1.0 - w3;
	const double inv = 1.0 / std::max (1, nc);
	double eH = 0.0, eIn = 0.0, guardMax = 0.0;

	for (int i = 0; i < numSamples; ++i)
	{
		// 歯擦音の検出(左右の平均)
		double mono = 0.0;
		for (int c = 0; c < nc; ++c)
			mono += static_cast<double> (in[c][i]);
		mono *= inv;
		const double s = std::fabs (sibHp_s_.run (sibHp_, mono));
		const double a = std::fabs (mono);
		sibEnv_ += (s - sibEnv_) * (s > sibEnv_ ? cSA : cSR);
		fullEnv_ += (a - fullEnv_) * (a > fullEnv_ ? cSA : cSR);
		double target = 1.0;
		if (p_.guardDb > 0.0 && fullEnv_ > 1e-6)
		{
			const double r = 20.0 * std::log10 (std::max (1e-9, sibEnv_) / fullEnv_);
			const double t = std::clamp ((r - kGuardStartDb) / (kGuardFullDb - kGuardStartDb), 0.0, 1.0);
			target = std::pow (10.0, -p_.guardDb * t / 20.0);
		}
		guardGain_ += (target - guardGain_) * (target < guardGain_ ? cGA : cGR);
		guardMax = std::max (guardMax, -20.0 * std::log10 (guardGain_));

		amount_ += (amountT - amount_) * cS;
		airDb_ += (airT - airDb_) * cS;
		if ((i & 31) == 0)
			updateShelf (airDb_);
		const double g = amount_ * guardGain_;

		for (int c = 0; c < nc; ++c)
		{
			Channel& ch = ch_[c];
			const double x = static_cast<double> (in[c][i]);
			double b = ch.srcHp.run (srcHp_, x);
			b = ch.srcLp1.run (srcLp_, b);
			b = ch.srcLp2.run (srcLp_, b);
			const double ab = std::fabs (b);
			ch.env += (ab - ch.env) * (ab > ch.env ? cEA : cER);
			double h = 0.0;
			if (ch.env > 1e-7)
			{
				const double u = std::clamp (b / ch.env, -1.0, 1.0);
				const double t2 = 2.0 * u * u - 1.0;
				const double t3 = (4.0 * u * u - 3.0) * u;
				h = (w2 * t2 + w3 * t3) * ch.env;
			}
			h = ch.harmHp1.run (harmHp_, h);
			h = ch.harmHp2.run (harmHp_, h);
			h *= g;
			double y = x + h;
			y = ch.shelf.run (shelf_, y);
			out[c][i] = static_cast<T> (y);
			eH += h * h;
			eIn += x * x;
		}
	}
	for (int c = nc; c < numChannels; ++c)
		for (int i = 0; i < numSamples; ++i)
			out[c][i] = in[c][i];
	const double n = std::max (1, numSamples * nc);
	m.harmDb = eH > 1e-20 * n ? static_cast<float> (10.0 * std::log10 (eH / n)) : -200.0f;
	m.inputDb = eIn > 1e-20 * n ? static_cast<float> (10.0 * std::log10 (eIn / n)) : -200.0f;
	m.guardDb = static_cast<float> (guardMax);
}

template void Dsp::process<Steinberg::Vst::Sample32> (Steinberg::Vst::Sample32* const*, Steinberg::Vst::Sample32* const*,
                                                       int, int, Meter&);
template void Dsp::process<Steinberg::Vst::Sample64> (Steinberg::Vst::Sample64* const*, Steinberg::Vst::Sample64* const*,
                                                       int, int, Meter&);

} // namespace Exciter
