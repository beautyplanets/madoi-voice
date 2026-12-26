// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace Retro {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kSmoothMs = 30.0;
constexpr double kBypassMs = 10.0;
constexpr double kBias = 0.2;        // 歪みの非対称さ(偶数倍音の量)
constexpr double kWidthMax = 0.7;
constexpr double kClipKnee = 0.5;   // -6 dBFS
constexpr double kClipCeil = 0.966; // -0.3 dBFS
// 2 系統のオールパスの係数(の 2 乗)。A を 1 サンプル遅らせると、B との位相差が 20Hz〜20kHz でほぼ 90°
constexpr double kA[4] = {0.6923878 * 0.6923878, 0.9360654322959 * 0.9360654322959, 0.9882295226860 * 0.9882295226860,
                          0.9987488452737 * 0.9987488452737};
constexpr double kB[4] = {0.4021921162426 * 0.4021921162426, 0.8561710882420 * 0.8561710882420,
                          0.9722909545651 * 0.9722909545651, 0.9952884791278 * 0.9952884791278};
} // namespace

//------------------------------------------------------------------------------
Biquad Biquad::lowShelf (double hz, double db, double sr)
{
	const double A = std::pow (10.0, db / 40.0), w = 2.0 * kPi * hz / sr;
	const double cs = std::cos (w), sn = std::sin (w), alpha = sn / 2.0 * std::sqrt (2.0); // S = 1
	const double sq = 2.0 * std::sqrt (A) * alpha;
	const double a0 = (A + 1) + (A - 1) * cs + sq;
	Biquad f;
	f.b0 = A * ((A + 1) - (A - 1) * cs + sq) / a0;
	f.b1 = 2 * A * ((A - 1) - (A + 1) * cs) / a0;
	f.b2 = A * ((A + 1) - (A - 1) * cs - sq) / a0;
	f.a1 = -2 * ((A - 1) + (A + 1) * cs) / a0;
	f.a2 = ((A + 1) + (A - 1) * cs - sq) / a0;
	return f;
}

Biquad Biquad::peak (double hz, double db, double q, double sr)
{
	const double A = std::pow (10.0, db / 40.0), w = 2.0 * kPi * hz / sr;
	const double alpha = std::sin (w) / (2.0 * q), cs = std::cos (w);
	const double a0 = 1 + alpha / A;
	Biquad f;
	f.b0 = (1 + alpha * A) / a0;
	f.b1 = -2 * cs / a0;
	f.b2 = (1 - alpha * A) / a0;
	f.a1 = -2 * cs / a0;
	f.a2 = (1 - alpha / A) / a0;
	return f;
}

Biquad Biquad::lowPass (double hz, double q, double sr)
{
	const double w = 2.0 * kPi * std::min (hz, sr * 0.45) / sr;
	const double alpha = std::sin (w) / (2.0 * q), cs = std::cos (w);
	const double a0 = 1 + alpha;
	Biquad f;
	f.b0 = (1 - cs) / 2 / a0;
	f.b1 = (1 - cs) / a0;
	f.b2 = f.b0;
	f.a1 = -2 * cs / a0;
	f.a2 = (1 - alpha) / a0;
	return f;
}

Biquad Biquad::highPass (double hz, double q, double sr)
{
	const double w = 2.0 * kPi * hz / sr;
	const double alpha = std::sin (w) / (2.0 * q), cs = std::cos (w);
	const double a0 = 1 + alpha;
	Biquad f;
	f.b0 = (1 + cs) / 2 / a0;
	f.b1 = -(1 + cs) / a0;
	f.b2 = f.b0;
	f.a1 = -2 * cs / a0;
	f.a2 = (1 - alpha) / a0;
	return f;
}

double Biquad::magnitudeDb (double hz, double sr) const
{
	const std::complex<double> z1 = std::polar (1.0, -2.0 * kPi * hz / sr), z2 = z1 * z1;
	const std::complex<double> h = (b0 + b1 * z1 + b2 * z2) / (1.0 + a1 * z1 + a2 * z2);
	return 20.0 * std::log10 (std::max (1e-9, std::abs (h)));
}

double toneResponseDb (const Params& p, double hz, double sr)
{
	double db = Biquad::lowShelf (p.bassFreq, p.bass, sr).magnitudeDb (hz, sr) +
	            Biquad::peak (p.harshFreq, p.harsh, 0.8, sr).magnitudeDb (hz, sr);
	if (p.soft < kSoftOff)
		db += Biquad::lowPass (p.soft, 0.6, sr).magnitudeDb (hz, sr);
	return db;
}

//------------------------------------------------------------------------------
void Dsp::prepare (double sampleRate)
{
	sr_ = sampleRate > 0.0 ? sampleRate : 48000.0;
	smoothCoef_ = 1.0 - std::exp (-1000.0 / (kSmoothMs * sr_));
	bypassStep_ = 1.0 / (kBypassMs * 0.001 * sr_);
	dcCoef_ = 1.0 - 2.0 * kPi * 10.0 / sr_;
	setParams (p_);
	reset ();
}

void Dsp::reset ()
{
	for (int c = 0; c < kMaxCh; ++c)
	{
		shelfS_[c] = bellS_[c] = lpS_[c] = State ();
		dc_[c] = dcIn_[c] = 0.0;
	}
	for (int c = 0; c < kMaxCh; ++c)
	{
		apA_[c] = AllpassChain ();
		apADelay_[c] = 0.0;
	}
	apB_ = AllpassChain ();
	apMix_ = widthTarget_ > 0.0 ? 1.0 : 0.0;
	widthCur_ = widthTarget_;
	mixCur_ = mixTarget_;
	bypassMix_ = p_.bypass ? 1.0 : 0.0;
}

void Dsp::setParams (const Params& p)
{
	p_ = p;
	shelf_ = Biquad::lowShelf (p.bassFreq, p.bass, sr_);
	bell_ = Biquad::peak (p.harshFreq, p.harsh, 0.8, sr_);
	lpOn_ = p.soft < kSoftOff;
	lp_ = Biquad::lowPass (p.soft, 0.6, sr_);
	// 歪み: f(x) = (tanh(d(x + b)) − tanh(db)) / (d(1 − tanh²(db)))(小さい音は傾き 1 = そのまま)
	const double w = std::clamp (p.warmth / 100.0, 0.0, 1.0);
	drive_ = 1.0 + 4.0 * w;
	bias_ = kBias;
	const double t = std::tanh (drive_ * bias_);
	satOffset_ = t;
	satNorm_ = 1.0 / (drive_ * (1.0 - t * t));
	widthTarget_ = std::clamp (p.width / 100.0, 0.0, 1.0) * kWidthMax;
	mixTarget_ = std::clamp (p.mix / 100.0, 0.0, 1.0);
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples)
{
	const int nc = std::min (numChannels, kMaxCh);
	const double w = std::clamp (p_.warmth / 100.0, 0.0, 1.0);
	for (int i = 0; i < numSamples; ++i)
	{
		double dry[kMaxCh] = {0.0, 0.0}, wet[kMaxCh] = {0.0, 0.0};
		for (int c = 0; c < nc; ++c)
		{
			const double x = static_cast<double> (in[c][i]);
			dry[c] = x;
			double y = bellS_[c].run (bell_, shelfS_[c].run (shelf_, x));
			if (w > 0.0)
			{
				const double s = (std::tanh (drive_ * (y + bias_)) - satOffset_) * satNorm_;
				y += (s - y) * w;
				// 非対称な歪みで出る直流を取る
				const double hp = y - dcIn_[c] + dcCoef_ * dc_[c];
				dcIn_[c] = y;
				dc_[c] = hp;
				y = hp;
			}
			if (lpOn_)
				y = lpS_[c].run (lp_, y);
			wet[c] = y;
		}

		mixCur_ += (mixTarget_ - mixCur_) * smoothCoef_;
		widthCur_ += (widthTarget_ - widthCur_) * smoothCoef_;
		const double bTarget = p_.bypass ? 1.0 : 0.0;
		if (bypassMix_ != bTarget)
			bypassMix_ = bTarget > bypassMix_ ? std::min (1.0, bypassMix_ + bypassStep_)
			                                  : std::max (0.0, bypassMix_ - bypassStep_);
		const double m = mixCur_;
		double y[kMaxCh];
		for (int c = 0; c < nc; ++c)
			y[c] = dry[c] + (wet[c] - dry[c]) * m;

		// 広がり(ステレオのときだけ)。広がり 0 のときはオールパスを通さない(波形をそのまま保つ)
		if (nc == 2)
		{
			apMix_ += ((widthTarget_ > 0.0 ? 1.0 : 0.0) - apMix_) * smoothCoef_;
			const double k = widthCur_ * m;
			const double side = apB_.run (kB, 0.5 * (wet[0] + wet[1])) * k;
			const double g = 1.0 / std::sqrt (1.0 + k * k); // 広げても(ステレオで聞いた)音量が変わらないように
			double a[2];
			for (int c = 0; c < 2; ++c)
			{
				a[c] = apADelay_[c]; // A は 1 サンプル遅らせる
				apADelay_[c] = apA_[c].run (kA, y[c]);
			}
			const double wide[2] = {(a[0] + side) * g, (a[1] - side) * g};
			for (int c = 0; c < 2; ++c)
				y[c] += (wide[c] - y[c]) * apMix_;
		}

		// 安全のためのソフトクリップ(-6dBFS までは何もしない、-0.3dBFS を超えない)
		for (int c = 0; c < nc; ++c)
		{
			const double v = std::fabs (y[c]);
			if (v > kClipKnee)
				y[c] = std::copysign (kClipKnee + (kClipCeil - kClipKnee) * std::tanh ((v - kClipKnee) / (kClipCeil - kClipKnee)),
				                      y[c]);
		}

		for (int c = 0; c < numChannels; ++c)
		{
			const int k = std::min (c, nc - 1);
			out[c][i] = static_cast<T> (y[k] + (dry[k] - y[k]) * bypassMix_);
		}
	}
}

template void Dsp::process<Steinberg::Vst::Sample32> (Steinberg::Vst::Sample32* const*, Steinberg::Vst::Sample32* const*,
                                                       int, int);
template void Dsp::process<Steinberg::Vst::Sample64> (Steinberg::Vst::Sample64* const*, Steinberg::Vst::Sample64* const*,
                                                       int, int);

} // namespace Retro
