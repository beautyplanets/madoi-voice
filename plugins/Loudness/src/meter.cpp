// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "meter.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace Loudness {

namespace {
constexpr double kPi = 3.14159265358979323846;
} // namespace

double Meter::toDb (double amp) { return amp > 1e-10 ? 20.0 * std::log10 (amp) : -200.0; }

int Meter::binOf (double lufs)
{
	const int b = static_cast<int> (std::floor ((lufs - kFloorLufs) * 10.0));
	return std::clamp (b, 0, kHistBins - 1);
}

void Meter::prepare (double sampleRate)
{
	sr_ = sampleRate > 0.0 ? sampleRate : 48000.0;
	subLen_ = std::max (1, static_cast<int> (std::lround (sr_ * 0.1)));

	// K 特性(BS.1770 の 48kHz の係数を、どのサンプルレートでも同じ特性になるように設計し直す)
	//  (K = tan(πf0/fs) による設計。48kHz で規格の係数と一致する)
	{
		const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
		const double K = std::tan (kPi * f0 / sr_), Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
		const double a0 = 1.0 + K / Q + K * K;
		shelf_.b0 = (Vh + Vb * K / Q + K * K) / a0;
		shelf_.b1 = 2.0 * (K * K - Vh) / a0;
		shelf_.b2 = (Vh - Vb * K / Q + K * K) / a0;
		shelf_.a1 = 2.0 * (K * K - 1.0) / a0;
		shelf_.a2 = (1.0 - K / Q + K * K) / a0;
	}
	{
		const double f0 = 38.13547087602444, Q = 0.5003270373238773;
		const double K = std::tan (kPi * f0 / sr_), a0 = 1.0 + K / Q + K * K;
		hp_.b0 = 1.0;
		hp_.b1 = -2.0;
		hp_.b2 = 1.0;
		hp_.a1 = 2.0 * (K * K - 1.0) / a0;
		hp_.a2 = (1.0 - K / Q + K * K) / a0;
	}

	// トゥルーピーク用の補間フィルタ(窓付き sinc、4 倍、48 タップ)
	const int N = kTpPhases * kTpTaps;
	double h[kTpPhases * kTpTaps];
	for (int n = 0; n < N; ++n)
	{
		const double t = (n - (N - 1) * 0.5) / kTpPhases;
		const double sinc = std::fabs (t) < 1e-9 ? 1.0 : std::sin (kPi * t) / (kPi * t);
		const double win = 0.42 - 0.5 * std::cos (2 * kPi * n / (N - 1)) + 0.08 * std::cos (4 * kPi * n / (N - 1));
		h[n] = sinc * win;
	}
	for (int p = 0; p < kTpPhases; ++p)
	{
		double sum = 0.0;
		for (int k = 0; k < kTpTaps; ++k)
			sum += h[p + kTpPhases * k];
		for (int k = 0; k < kTpTaps; ++k)
			tpCoef_[p][k] = h[p + kTpPhases * k] / sum;
	}
	reset ();
}

void Meter::reset ()
{
	for (int c = 0; c < 2; ++c)
	{
		shelf_.z1[c] = shelf_.z2[c] = hp_.z1[c] = hp_.z2[c] = 0.0;
		for (double& v : tpHist_[c])
			v = 0.0;
	}
	subPos_ = 0;
	subSum_ = 0.0;
	for (double& v : sub_)
		v = 0.0;
	subIndex_ = subCount_ = 0;
	momentary_ = shortTerm_ = kFloorLufs;
	std::fill (std::begin (intCount_), std::end (intCount_), 0);
	std::fill (std::begin (intEnergy_), std::end (intEnergy_), 0.0);
	std::fill (std::begin (lraCount_), std::end (lraCount_), 0);
	blocksTotal_ = 0;
	tpPos_ = 0;
	tpMax_ = tpBlock_ = 0.0;
}

void Meter::endOfSubBlock ()
{
	sub_[subIndex_] = subSum_;
	subIndex_ = (subIndex_ + 1) % 30;
	subCount_ = std::min (subCount_ + 1, 30);
	subSum_ = 0.0;
	subPos_ = 0;
	++blocksTotal_;

	auto meanOf = [this] (int count) {
		double s = 0.0;
		for (int i = 1; i <= count; ++i)
			s += sub_[(subIndex_ - i + 30) % 30];
		return s / (static_cast<double> (count) * subLen_);
	};
	if (subCount_ >= 4)
	{
		const double ms = meanOf (4);
		momentary_ = std::max (kFloorLufs, lufsOf (ms));
		const double l = lufsOf (ms);
		if (l >= kFloorLufs) // 絶対ゲート
		{
			const int b = binOf (l);
			++intCount_[b];
			intEnergy_[b] += ms;
		}
	}
	if (subCount_ >= 30)
	{
		const double l = lufsOf (meanOf (30));
		shortTerm_ = std::max (kFloorLufs, l);
		if (l >= kFloorLufs)
			++lraCount_[binOf (l)];
	}
	else if (subCount_ >= 4)
		shortTerm_ = std::max (kFloorLufs, lufsOf (meanOf (subCount_))); // 3 秒たまるまでは、たまった分で
}

double Meter::integrated () const
{
	double e = 0.0;
	long long n = 0;
	for (int b = 0; b < kHistBins; ++b)
	{
		e += intEnergy_[b];
		n += intCount_[b];
	}
	if (n == 0)
		return kFloorLufs;
	const double gate = lufsOf (e / n) - 10.0; // 相対ゲート
	e = 0.0;
	n = 0;
	for (int b = binOf (gate); b < kHistBins; ++b)
	{
		e += intEnergy_[b];
		n += intCount_[b];
	}
	return n > 0 ? lufsOf (e / n) : kFloorLufs;
}

double Meter::lra () const
{
	// 短期の値の(エネルギーでの)平均から -20LU を相対ゲートにして、残りの 10%〜95% の幅
	double e = 0.0;
	long long n = 0;
	for (int b = 0; b < kHistBins; ++b)
	{
		const double l = kFloorLufs + (b + 0.5) * 0.1;
		e += lraCount_[b] * std::pow (10.0, (l + 0.691) / 10.0);
		n += lraCount_[b];
	}
	if (n == 0)
		return 0.0;
	const int g = binOf (lufsOf (e / n) - 20.0);
	long long total = 0;
	for (int b = g; b < kHistBins; ++b)
		total += lraCount_[b];
	if (total < 2)
		return 0.0;
	auto percentile = [&] (double q) {
		const double want = q * (total - 1);
		long long acc = 0;
		for (int b = g; b < kHistBins; ++b)
		{
			acc += lraCount_[b];
			if (acc > want)
				return kFloorLufs + (b + 0.5) * 0.1;
		}
		return kFloorLufs + kHistBins * 0.1;
	};
	return std::max (0.0, percentile (0.95) - percentile (0.10));
}

template <typename T>
void Meter::process (T* const* in, int numChannels, int numSamples)
{
	const int nc = std::min (numChannels, 2);
	for (int i = 0; i < numSamples; ++i)
	{
		double sq = 0.0;
		for (int c = 0; c < nc; ++c)
		{
			const double x = static_cast<double> (in[c][i]);
			const double k = hp_.run (c, shelf_.run (c, x));
			sq += k * k;

			// トゥルーピーク
			tpHist_[c][tpPos_] = x;
			double peak = std::fabs (x);
			for (int p = 0; p < kTpPhases; ++p)
			{
				double y = 0.0;
				for (int t = 0; t < kTpTaps; ++t)
					y += tpCoef_[p][t] * tpHist_[c][(tpPos_ - t + kTpTaps) % kTpTaps];
				peak = std::max (peak, std::fabs (y));
			}
			tpBlock_ = std::max (tpBlock_, peak);
			tpMax_ = std::max (tpMax_, peak);
		}
		if (nc == 1)
			sq *= 2.0; // モノラルは左右に同じ音が出ているものとして扱う
		tpPos_ = (tpPos_ + 1) % kTpTaps;
		subSum_ += sq;
		if (++subPos_ >= subLen_)
			endOfSubBlock ();
	}
}

template void Meter::process<Steinberg::Vst::Sample32> (Steinberg::Vst::Sample32* const*, int, int);
template void Meter::process<Steinberg::Vst::Sample64> (Steinberg::Vst::Sample64* const*, int, int);

} // namespace Loudness
