// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "analyzer.h"
#include "samplering.h"

#include <algorithm>
#include <cmath>

namespace Madoi {

SpectrumAnalyzer::SpectrumAnalyzer () : display_ (kPoints, kFloorDb)
{
}

double SpectrumAnalyzer::pointHz (int i) const
{
	const double t = static_cast<double> (i) / (kPoints - 1);
	return kMinHz * std::pow (kMaxHz / kMinHz, t);
}

float SpectrumAnalyzer::levelAtHz (double hz) const
{
	if (hz <= kMinHz)
		return display_.front ();
	if (hz >= kMaxHz)
		return display_.back ();
	const double t = std::log (hz / kMinHz) / std::log (kMaxHz / kMinHz) * (kPoints - 1);
	const int i = static_cast<int> (t);
	const double f = t - i;
	if (i + 1 >= kPoints)
		return display_.back ();
	return static_cast<float> (display_[i] * (1.0 - f) + display_[i + 1] * f);
}

// サンプルレートに応じて FFT サイズを決める(分解能をおよそ 6Hz 以下に保つ)
void SpectrumAnalyzer::configure (double sampleRate)
{
	sr_ = sampleRate;
	int n = 8192;
	while (sampleRate / n > 7.0 && n < 32768)
		n *= 2;
	n_ = n;
	fft_.init (n_);

	// Blackman-Harris(4 項)
	window_.resize (n_);
	const double pi = 3.14159265358979323846;
	double sum = 0.0;
	for (int i = 0; i < n_; ++i)
	{
		const double x = 2.0 * pi * i / n_;
		const double w = 0.35875 - 0.48829 * std::cos (x) + 0.14128 * std::cos (2 * x) -
		                 0.01168 * std::cos (3 * x);
		window_[i] = static_cast<float> (w);
		sum += w;
	}
	// 振幅 1 のサイン波がピークで 1(0dB)になる係数(パワーなので 2 乗)
	const double amp = 2.0 / sum;
	norm_ = static_cast<float> (amp * amp);

	time_.assign (n_, 0.0f);
	re_.assign (n_, 0.0f);
	im_.assign (n_, 0.0f);
	const int bins = n_ / 2 + 1;
	power_.assign (bins, 0.0);
	prefix_.assign (bins + 1, 0.0);

	map_.assign (kPoints, PointMap ());
	const double binHz = sr_ / n_;
	const double halfBand = std::pow (2.0, kSmoothOct * 0.5);
	for (int i = 0; i < kPoints; ++i)
	{
		const double hz = pointHz (i);
		PointMap& m = map_[i];
		m.slopeDb = static_cast<float> (kSlopeDbPerOct * std::log2 (hz / 1000.0));
		m.valid = hz < sr_ * 0.5;
		m.center = hz / binHz;
		const double lo = hz / halfBand / binHz;
		const double hi = hz * halfBand / binHz;
		if (hi - lo >= 2.0)
		{
			m.lo = std::max (0, static_cast<int> (std::ceil (lo)));
			m.hi = std::min (bins - 1, static_cast<int> (std::floor (hi)));
		}
		else
		{
			m.lo = 0;
			m.hi = -1;
		}
	}
	lastWritePos_ = 0;
}

void SpectrumAnalyzer::decay (double dt)
{
	const float a = static_cast<float> (1.0 - std::exp (-dt / kReleaseSec));
	for (float& v : display_)
	{
		v += (kFloorDb - v) * a;
		if (v < kFloorDb)
			v = kFloorDb;
	}
}

void SpectrumAnalyzer::update (const SampleRing* ring, double sampleRate, double dt)
{
	if (dt <= 0.0)
		dt = 1.0 / 60.0;
	if (dt > 0.5)
		dt = 0.5;

	if (!ring)
	{
		decay (dt);
		return;
	}

	const double sr = sampleRate;
	if (sr > 0.0 && sr != sr_)
		configure (sr);
	if (n_ == 0)
		return;

	const uint64_t wp = ring->writePos ();
	if (wp == lastWritePos_)
	{
		// 音声が来ていない(ホストが止まっている等)。少し待ってから減衰させる。
		idle_ += dt;
		if (idle_ > 0.15)
			decay (dt);
		return;
	}
	idle_ = 0.0;
	lastWritePos_ = wp;

	if (!ring->read (wp, time_.data (), static_cast<uint32_t> (n_)))
		return; // 読み遅れて上書きされた。このフレームは飛ばす。

	for (int i = 0; i < n_; ++i)
	{
		re_[i] = time_[i] * window_[i];
		im_[i] = 0.0f;
	}
	fft_.forward (re_.data (), im_.data ());

	const int bins = n_ / 2 + 1;
	prefix_[0] = 0.0;
	for (int k = 0; k < bins; ++k)
	{
		const double p = (static_cast<double> (re_[k]) * re_[k] + static_cast<double> (im_[k]) * im_[k]) * norm_;
		power_[k] = p;
		prefix_[k + 1] = prefix_[k] + p;
	}

	const float aAtk = static_cast<float> (1.0 - std::exp (-dt / kAttackSec));
	const float aRel = static_cast<float> (1.0 - std::exp (-dt / kReleaseSec));

	for (int i = 0; i < kPoints; ++i)
	{
		const PointMap& m = map_[i];
		float db = kFloorDb;
		if (m.valid)
		{
			double p;
			if (m.hi >= m.lo)
			{
				p = (prefix_[m.hi + 1] - prefix_[m.lo]) / (m.hi - m.lo + 1);
			}
			else
			{
				const int k0 = std::min (bins - 1, static_cast<int> (m.center));
				const int k1 = std::min (bins - 1, k0 + 1);
				const double f = m.center - k0;
				p = power_[k0] * (1.0 - f) + power_[k1] * f;
			}
			db = static_cast<float> (10.0 * std::log10 (p + 1e-30)) + m.slopeDb;
			if (db < kFloorDb)
				db = kFloorDb;
		}
		float& cur = display_[i];
		cur += (db - cur) * (db > cur ? aAtk : aRel);
	}
}

} // namespace Madoi
