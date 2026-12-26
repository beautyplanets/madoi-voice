// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace Shift {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kLatencyMs = 22.0;
constexpr double kMaxPeriodMs = Tune::kMarkMaxPeriodMs;
constexpr double kUnvoicedMs = Tune::kMarkUnvoicedMs;
constexpr double kSmoothMs = 20.0;
} // namespace

void Dsp::prepare (double sampleRate, int maxChannels)
{
	sr_ = sampleRate > 0 ? sampleRate : 48000.0;
	maxCh_ = std::max (1, maxChannels);
	tracker_.prepare (sr_);
	latency_ = static_cast<int> (kLatencyMs * 0.001 * sr_);
	uint32_t n = 1;
	while (n < static_cast<uint32_t> (sr_ * 0.15))
		n <<= 1;
	mask_ = n - 1;
	in_.assign (maxCh_, std::vector<float> (n, 0.0f));
	ola_.assign (maxCh_, std::vector<float> (n, 0.0f));
	marks_.prepare (sr_, mask_);
	grains_.resize (maxCh_);
	for (auto& g : grains_)
		g.prepare (sr_);
	reset ();
}

void Dsp::reset ()
{
	for (auto& b : in_)
		std::fill (b.begin (), b.end (), 0.0f);
	for (auto& b : ola_)
		std::fill (b.begin (), b.end (), 0.0f);
	tracker_.reset ();
	now_ = 0;
	marks_.reset ();
	for (auto& g : grains_)
		g.reset ();
	nextSynth_ = -static_cast<double> (latency_);
	voiced_ = false;
	inNote_ = 0.0;
	wet_ = p_.bypass ? 0.0 : p_.mix;
	dryMix_ = p_.bypass ? 1.0 : 1.0 - p_.mix;
}

void Dsp::setParams (const Params& p)
{
	p_ = p;
	tracker_.setThresholdDb (p_.sensitivity);
	marks_.setSensitivity (p_.sensitivity);
	ratio_ = std::exp2 (p_.semitones / 12.0);
	formantRatio_ = std::pow (ratio_, std::clamp (p_.formant, 0.0, 1.0));
}

float Dsp::inAt (int ch, double pos) const
{
	// 3 次補間(直線だと、位置の端数によって高い音が弱くなる)
	const double fl = std::floor (pos);
	const double t = pos - fl;
	const uint32_t i = static_cast<uint32_t> (static_cast<int64_t> (fl));
	const std::vector<float>& b = in_[ch];
	const double y0 = b[(i - 1) & mask_], y1 = b[i & mask_], y2 = b[(i + 1) & mask_], y3 = b[(i + 2) & mask_];
	const double c1 = 0.5 * (y2 - y0);
	const double c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3;
	const double c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
	return static_cast<float> (((c3 * t + c2) * t + c1) * t + y1);
}

// 出力の時刻 upTo(入力の通し番号で)までに始まる粒を、重ね合わせ用のバッファに足す
void Dsp::synthesize (int64_t upTo)
{
	const int64_t newest = now_ - 1;
	const double unv = kUnvoicedMs * 0.001 * sr_;
	for (;;)
	{
		// 次の合成の印のための粒
		const double ts = nextSynth_;
		// 中心に近い分析の印(粒の右端までデータがあるもの)
		const Tune::Mark* best = nullptr;
		double bestDist = 1e30;
		for (const Tune::Mark& mk : marks_.marks ())
		{
			const double P = mk.period > 0.0 ? mk.period : unv;
			const double Ps = mk.period > 0.0 ? P / ratio_ : unv;
			const double lh = std::min (P, Ps) * std::max (1.0, formantRatio_);
			if (mk.fine + lh + 3.0 > static_cast<double> (newest))
				continue;
			const double d = std::fabs (mk.fine - ts);
			if (d < bestDist)
			{
				bestDist = d;
				best = &mk;
			}
		}
		const bool voiced = best && best->period > 0.0;
		const double Pa = voiced ? best->period : unv;
		const double Ps = voiced ? Pa / ratio_ : unv;
		const double lh = voiced ? std::min (Pa, Ps) : unv; // 粒の半分の長さ(出力側)
		if (ts - lh > static_cast<double> (upTo))
			return; // まだ始めなくてよい

		// 元にする位置: 有声なら分析の印、無声ならその時刻そのもの(データのある所まで)
		double center = voiced ? best->fine : ts;
		const double f = voiced ? formantRatio_ : 1.0; // 粒を読む速さ
		center = std::min (center, static_cast<double> (newest) - lh * f - 3.0);
		const int64_t t0 = static_cast<int64_t> (std::lround (ts));
		const Tune::Neighbor nb = voiced ? marks_.neighbor (*best, ts, lh * f, static_cast<double> (newest), ratio_) : Tune::Neighbor {}; // 混ぜる隣の周期
		const double frac = ts - static_cast<double> (t0); // 印の端数。粒の位置を 1 サンプルより細かく合わせる
		if (voiced)
		{
			for (int c = 0; c < maxCh_; ++c)
			{
				const auto read = [&] (double d) {
					const double v = inAt (c, center + d);
					return nb.blend > 0.0 ? v + (inAt (c, nb.fine + d) - v) * nb.blend : v;
				};
				const int n = grains_[c].make (read, lh, frac, Pa, Ps, ratio_, f);
				for (int k = -n; k <= n; ++k)
					ola_[c][static_cast<uint32_t> (t0 + k) & mask_] += static_cast<float> (grains_[c].at (k, n));
			}
		}
		else
		{
			const int n = static_cast<int> (lh);
			for (int k = -n; k <= n; ++k)
			{
				const double w = 0.5 + 0.5 * std::cos (kPi * std::clamp ((k - frac) / lh, -1.0, 1.0));
				for (int c = 0; c < maxCh_; ++c)
					ola_[c][static_cast<uint32_t> (t0 + k) & mask_] += static_cast<float> (inAt (c, center + (k - frac)) * w);
			}
		}
		nextSynth_ = ts + Ps;
	}
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m)
{
	const int nc = std::min (numChannels, maxCh_);
	const double inv = 1.0 / std::max (1, numChannels);
	const double cs = 1.0 - std::exp (-1.0 / (kSmoothMs * 0.001 * sr_));
	const double wetT = p_.bypass ? 0.0 : p_.mix, dryT = p_.bypass ? 1.0 : 1.0 - p_.mix;
	const double maxP = kMaxPeriodMs * 0.001 * sr_;

	for (int i = 0; i < numSamples; ++i)
	{
		double x = 0.0;
		for (int c = 0; c < numChannels; ++c)
			x += static_cast<double> (in[c][i]);
		x *= inv;
		const uint32_t w = static_cast<uint32_t> (now_) & mask_;
		for (int c = 0; c < nc; ++c)
			in_[c][w] = static_cast<float> (in[c][i]);
		for (int c = nc; c < maxCh_; ++c)
			in_[c][w] = static_cast<float> (x);
		++now_;
		const bool detected = tracker_.push (static_cast<float> (x));
		if (detected)
		{
			voiced_ = tracker_.voiced ();
			if (voiced_)
				inNote_ = 69.0 + 12.0 * std::log2 (tracker_.hz () / 440.0);
		}
		marks_.push (x, tracker_, detected, nextSynth_, latency_);

		// 出力するのは latency_ 前の時刻
		const int64_t u = now_ - 1 - latency_;
		synthesize (u);
		marks_.dropBefore (static_cast<double> (u) - 3.0 * maxP);

		wet_ += (wetT - wet_) * cs;
		dryMix_ += (dryT - dryMix_) * cs;
		const uint32_t r = static_cast<uint32_t> (u) & mask_;
		for (int c = 0; c < nc; ++c)
		{
			out[c][i] = static_cast<T> (ola_[c][r] * wet_ + in_[c][r] * dryMix_);
		}
		for (int c = 0; c < maxCh_; ++c)
			ola_[c][r] = 0.0f;
		for (int c = nc; c < numChannels; ++c)
			out[c][i] = out[0][i];
	}
	m.inNote = voiced_ ? static_cast<float> (inNote_) : 0.0f;
	m.outNote = voiced_ ? static_cast<float> (inNote_ + p_.semitones) : 0.0f;
}

template void Dsp::process<Steinberg::Vst::Sample32> (Steinberg::Vst::Sample32* const*, Steinberg::Vst::Sample32* const*,
                                                       int, int, Meter&);
template void Dsp::process<Steinberg::Vst::Sample64> (Steinberg::Vst::Sample64* const*, Steinberg::Vst::Sample64* const*,
                                                       int, int, Meter&);

} // namespace Shift
