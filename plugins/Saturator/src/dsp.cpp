// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include <algorithm>
#include <cmath>

namespace Saturator {

namespace {
constexpr double kPi = 3.14159265358979323846;

double besselI0 (double x)
{
	double sum = 1.0, term = 1.0;
	for (int k = 1; k < 40; ++k)
	{
		term *= (x / (2.0 * k)) * (x / (2.0 * k));
		sum += term;
	}
	return sum;
}

double coefFor (double sec, double sr) { return 1.0 - std::exp (-1.0 / (sec * sr)); }
} // namespace

double Dsp::curve (double x, double amountPercent)
{
	const double g = std::pow (10.0, amountToDriveDb (amountPercent) / 20.0);
	const double b = amountToBias (amountPercent);
	const double t = std::tanh (b);
	const double n = 1.0 / (g * (1.0 - t * t)); // 小さい音での利得を 1 に
	return (std::tanh (g * x + b) - t) * n;
}

double Dsp::Weight::run (double x)
{
	const double h = hb0 * x + hz1;
	hz1 = hb1 * x - ha1 * h + hz2;
	hz2 = hb2 * x - ha2 * h;
	const double y = sb0 * h + sz1;
	sz1 = sb1 * h - sa1 * y + sz2;
	sz2 = sb2 * h - sa2 * y;
	return y;
}

void Dsp::setupWeight (Weight& w) const
{
	// ハイパス 100Hz、Q 0.707
	{
		const double w0 = 2.0 * kPi * 100.0 / sr_, c = std::cos (w0), al = std::sin (w0) / (2.0 * 0.7071);
		const double a0 = 1.0 + al;
		w.hb0 = (1.0 + c) / 2.0 / a0;
		w.hb1 = -(1.0 + c) / a0;
		w.hb2 = w.hb0;
		w.ha1 = -2.0 * c / a0;
		w.ha2 = (1.0 - al) / a0;
	}
	// 高域シェルフ 2kHz、+3dB、S = 1
	{
		const double A = std::pow (10.0, 3.0 / 40.0);
		const double w0 = 2.0 * kPi * std::min (2000.0, sr_ * 0.45) / sr_, c = std::cos (w0), s = std::sin (w0);
		const double al = s / 2.0 * std::sqrt (2.0);
		const double sq = 2.0 * std::sqrt (A) * al;
		const double a0 = (A + 1) - (A - 1) * c + sq;
		w.sb0 = A * ((A + 1) + (A - 1) * c + sq) / a0;
		w.sb1 = -2 * A * ((A - 1) + (A + 1) * c) / a0;
		w.sb2 = A * ((A + 1) + (A - 1) * c - sq) / a0;
		w.sa1 = 2 * ((A - 1) - (A + 1) * c) / a0;
		w.sa2 = ((A + 1) - (A - 1) * c - sq) / a0;
	}
	w.clear ();
}

void Dsp::prepare (double sampleRate)
{
	sr_ = sampleRate > 0 ? sampleRate : 48000.0;
	// FIR: 4 倍の側で、元の 0.47fs で切る(カイザー窓 β = 9)
	const double fc = 0.47 / kOver; // 4 倍の側のサンプルレートに対する割合
	const double beta = 9.0, i0b = besselI0 (beta);
	const int mid = (kTaps - 1) / 2;
	double sum = 0.0;
	for (int i = 0; i < kTaps; ++i)
	{
		const double n = i - mid;
		const double s = n == 0 ? 2.0 * fc : std::sin (2.0 * kPi * fc * n) / (kPi * n);
		const double r = n / mid;
		h_[i] = s * besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0b;
		sum += h_[i];
	}
	for (auto& v : h_)
		v /= sum;
	for (int c = 0; c < kMaxChannels; ++c)
	{
		upHist_[c].assign (2 * kPhaseTaps, 0.0);
		downHist_[c].assign (2 * kTaps, 0.0);
		dry_[c].assign (kLatency, 0.0);
	}
	aDc_ = 2.0 * kPi * 5.0 / sr_;
	aPow_ = coefFor (0.4, sr_);
	aComp_ = coefFor (0.03, sr_);
	aParam_ = coefFor (0.02, sr_);
	setupWeight (wIn_);
	setupWeight (wWet_);
	reset ();
}

void Dsp::updateTargets ()
{
	tgtDrive_ = std::pow (10.0, amountToDriveDb (p_.amount) / 20.0);
	tgtBias_ = amountToBias (p_.amount);
	tgtMix_ = std::clamp (p_.mix / 100.0, 0.0, 1.0);
}

void Dsp::reset ()
{
	for (int c = 0; c < kMaxChannels; ++c)
	{
		std::fill (upHist_[c].begin (), upHist_[c].end (), 0.0);
		std::fill (downHist_[c].begin (), downHist_[c].end (), 0.0);
		std::fill (dry_[c].begin (), dry_[c].end (), 0.0);
		dcX_[c] = dcY_[c] = 0.0;
	}
	upPos_ = downPos_ = dryPos_ = 0;
	wIn_.clear ();
	wWet_.clear ();
	pIn_ = pWet_ = 0.0;
	compDb_ = 0.0;
	compSm_ = 1.0;
	updateTargets ();
	drive_ = tgtDrive_;
	bias_ = tgtBias_;
	mix_ = tgtMix_;
	bypassMix_ = p_.bypass ? 0.0 : 1.0;
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m)
{
	const int nc = std::min (numChannels, static_cast<int> (kMaxChannels));
	updateTargets ();
	const double bypassTarget = p_.bypass ? 0.0 : 1.0;
	double sIn = 0.0, sOut = 0.0, pkIn = 0.0, pkSat = 0.0;
	for (int i = 0; i < numSamples; ++i)
	{
		drive_ += (tgtDrive_ - drive_) * aParam_;
		bias_ += (tgtBias_ - bias_) * aParam_;
		mix_ += (tgtMix_ - mix_) * aParam_;
		bypassMix_ += (bypassTarget - bypassMix_) * aParam_;
		const double t = std::tanh (bias_);
		const double nrm = 1.0 / (drive_ * (1.0 - t * t));

		double inMono = 0.0, wetMono = 0.0;
		double wet[kMaxChannels] = {}, dry[kMaxChannels] = {};
		// 補間の履歴に書く
		upPos_ = upPos_ == 0 ? kPhaseTaps - 1 : upPos_ - 1;
		const int w = upPos_;
		for (int c = 0; c < nc; ++c)
		{
			const double x = static_cast<double> (in[c][i]);
			inMono += x;
			upHist_[c][w] = upHist_[c][w + kPhaseTaps] = x;
			// 原音の遅延
			dry[c] = dry_[c][dryPos_];
			dry_[c][dryPos_] = x;
		}
		dryPos_ = dryPos_ + 1 >= kLatency ? 0 : dryPos_ + 1;

		for (int ph = 0; ph < kOver; ++ph)
		{
			// 4 倍の側の 1 サンプル(位相 ph)
			downPos_ = downPos_ == 0 ? kTaps - 1 : downPos_ - 1;
			for (int c = 0; c < nc; ++c)
			{
				const double* hist = &upHist_[c][w]; // hist[k] = k サンプル前の入力
				double u = 0.0;
				for (int k = 0, j = ph; j < kTaps; ++k, j += kOver)
					u += h_[j] * hist[k];
				u *= kOver;
				// 飽和
				const double sat = (std::tanh (drive_ * u + bias_) - t) * nrm;
				pkIn = std::max (pkIn, std::abs (u));
				pkSat = std::max (pkSat, std::abs (sat));
				downHist_[c][downPos_] = downHist_[c][downPos_ + kTaps] = sat;
			}
			// 4 倍から元に戻す。元のサンプルの時刻に当たる位相 0 の所だけ計算する(遅れがちょうど 48 サンプルになる)
			if (ph != 0)
				continue;
			for (int c = 0; c < nc; ++c)
			{
				const double* dh = &downHist_[c][downPos_];
				double y = 0.0;
				for (int j = 0; j < kTaps; ++j)
					y += h_[j] * dh[j];
				// 直流を取る
				const double hp = y - dcX_[c] + (1.0 - aDc_) * dcY_[c];
				dcX_[c] = y;
				dcY_[c] = hp;
				wet[c] = hp;
				wetMono += hp;
			}
		}
		inMono /= nc;
		wetMono /= nc;
		// 補償(重みを付けたパワーの比)。入力側は遅らせていない音だが、0.4 秒の平均なので遅れは無視できる
		const double wi = wIn_.run (inMono), ww = wWet_.run (wetMono);
		pIn_ += (wi * wi - pIn_) * aPow_;
		pWet_ += (ww * ww - pWet_) * aPow_;
		if (pIn_ > 1e-6 && pWet_ > 1e-12) // -60dBFS 以上
			compDb_ = std::clamp (10.0 * std::log10 (pIn_ / pWet_), -6.0, 12.0);
		const double cg = std::pow (10.0, compDb_ / 20.0);
		compSm_ += (cg - compSm_) * aComp_;

		const double wm = mix_ * bypassMix_;
		for (int c = 0; c < nc; ++c)
		{
			const double y = dry[c] * (1.0 - wm) + wet[c] * compSm_ * wm;
			out[c][i] = static_cast<T> (y);
			sOut += y * y;
		}
		for (int c = 0; c < nc; ++c)
			sIn += dry[c] * dry[c];
	}
	const double n = std::max (1, numSamples * nc);
	m.inDb = sIn > 0 ? static_cast<float> (10.0 * std::log10 (sIn / n)) : -200.0f;
	m.outDb = sOut > 0 ? static_cast<float> (10.0 * std::log10 (sOut / n)) : -200.0f;
	m.compDb = static_cast<float> (20.0 * std::log10 (compSm_));
	m.squashDb = (pkIn > 1e-6 && pkSat > 1e-9 && !p_.bypass) ? static_cast<float> (std::max (0.0, 20.0 * std::log10 (pkIn / pkSat))) : 0.0f;
}

template void Dsp::process<float> (float* const*, float* const*, int, int, Meter&);
template void Dsp::process<double> (double* const*, double* const*, int, int, Meter&);

} // namespace Saturator
