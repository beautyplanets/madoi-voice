// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace MultiComp {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kRmsMs = 10.0;
constexpr double kSmoothMs = 20.0;
constexpr double kBypassMs = 10.0;
constexpr double kFloorDb = -120.0;

double coefFor (double ms, double sr) { return 1.0 - std::exp (-1000.0 / (std::max (0.01, ms) * sr)); }
} // namespace

double gainReduction (double x, double threshold, double ratio, double knee)
{
	const double slope = 1.0 - 1.0 / std::max (1.0, ratio);
	const double over = x - threshold;
	if (knee > 0.0 && std::fabs (over) <= knee * 0.5)
	{
		const double t = over + knee * 0.5;
		return slope * t * t / (2.0 * knee);
	}
	return over > 0.0 ? slope * over : 0.0;
}

double effectiveXoverHigh (double low, double high) { return std::max (high, low * kMinXoverRatio); }

void Dsp::Coef::set (double hz, double sr)
{
	const double f = std::clamp (hz, 10.0, sr * 0.45);
	g = std::tan (kPi * f / sr);
	a1 = 1.0 / (1.0 + g * (g + 1.41421356237309505));
}

void Dsp::prepare (double sampleRate)
{
	sr_ = sampleRate > 0.0 ? sampleRate : 48000.0;
	rmsCoef_ = coefFor (kRmsMs, sr_);
	smoothCoef_ = coefFor (kSmoothMs, sr_);
	bypassStep_ = 1.0 / (kBypassMs * 0.001 * sr_);
	setParams (p_);
	reset ();
}

void Dsp::reset ()
{
	for (int c = 0; c < kMaxCh; ++c)
	{
		split1_[c] = Split ();
		split2_[c] = Split ();
		allpass_[c] = Svf ();
	}
	for (auto& b : band_)
	{
		b.gr = 0.0;
		b.ms = 0.0;
		b.gainCur = b.gainTarget;
		b.compAmt = b.compTarget;
	}
	masterCur_ = masterTarget_;
	bypassMix_ = p_.bypass ? 1.0 : 0.0;
}

void Dsp::setParams (const Params& p)
{
	p_ = p;
	c1_.set (p.xoverLow, sr_);
	c2_.set (effectiveXoverHigh (p.xoverLow, p.xoverHigh), sr_);
	bool anySolo = false;
	for (const auto& b : p.band)
		anySolo = anySolo || b.solo;
	for (int k = 0; k < kBands; ++k)
	{
		const BandParams& bp = p.band[k];
		Band& b = band_[k];
		b.attackCoef = coefFor (bp.attackMs, sr_);
		b.releaseCoef = coefFor (bp.releaseMs, sr_);
		const bool audible = !anySolo || bp.solo;
		b.gainTarget = audible ? (bp.active ? std::pow (10.0, bp.gain / 20.0) : 1.0) : 0.0;
		b.compTarget = bp.active ? 1.0 : 0.0;
	}
	masterTarget_ = std::pow (10.0, p.master / 20.0);
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, float reduction[kBands],
                   float level[kBands])
{
	const int nc = std::min (numChannels, kMaxCh);
	double maxGr[kBands] = {0.0, 0.0, 0.0};
	double maxLev[kBands] = {kFloorDb, kFloorDb, kFloorDb};
	double bands[kMaxCh][kBands];
	for (int i = 0; i < numSamples; ++i)
	{
		// 帯域分割
		double det[kBands] = {0.0, 0.0, 0.0};
		for (int c = 0; c < nc; ++c)
		{
			const double x = static_cast<double> (in[c][i]);
			double lo, rest, mid, hi, lp, bp, hp;
			split1_[c].run (x, c1_.g, c1_.a1, lo, rest);
			split2_[c].run (rest, c2_.g, c2_.a1, mid, hi);
			allpass_[c].run (lo, c2_.g, c2_.a1, lp, bp, hp);
			bands[c][0] = lo - 2.0 * 1.41421356237309505 * bp; // f2 のオールパス
			bands[c][1] = mid;
			bands[c][2] = hi;
			for (int k = 0; k < kBands; ++k)
			{
				const double s = bands[c][k];
				det[k] = p_.band[k].rms ? std::max (det[k], s * s) : std::max (det[k], std::fabs (s));
			}
		}

		const double bTarget = p_.bypass ? 1.0 : 0.0;
		if (bypassMix_ != bTarget)
			bypassMix_ = bTarget > bypassMix_ ? std::min (1.0, bypassMix_ + bypassStep_)
			                                  : std::max (0.0, bypassMix_ - bypassStep_);
		masterCur_ += (masterTarget_ - masterCur_) * smoothCoef_;

		double g[kBands];
		for (int k = 0; k < kBands; ++k)
		{
			Band& b = band_[k];
			const BandParams& bp = p_.band[k];
			double levDb;
			if (bp.rms)
			{
				b.ms += (det[k] - b.ms) * rmsCoef_;
				levDb = b.ms > 1e-12 ? 10.0 * std::log10 (b.ms) + 3.0103 : kFloorDb;
			}
			else
				levDb = det[k] > 1e-6 ? 20.0 * std::log10 (det[k]) : kFloorDb;
			maxLev[k] = std::max (maxLev[k], levDb);
			const double target = gainReduction (levDb, bp.threshold, bp.ratio, p_.knee);
			b.gr += (target - b.gr) * (target > b.gr ? b.attackCoef : b.releaseCoef);
			b.gainCur += (b.gainTarget - b.gainCur) * smoothCoef_;
			b.compAmt += (b.compTarget - b.compAmt) * smoothCoef_;
			const double grShown = b.gr * b.compAmt;
			maxGr[k] = std::max (maxGr[k], grShown);
			g[k] = std::pow (10.0, -grShown / 20.0) * b.gainCur * masterCur_;
		}

		for (int c = 0; c < numChannels; ++c)
		{
			const double x = static_cast<double> (in[c][i]);
			const int src = c < nc ? c : 0;
			const double wet = bands[src][0] * g[0] + bands[src][1] * g[1] + bands[src][2] * g[2];
			out[c][i] = static_cast<T> (wet + (x - wet) * bypassMix_);
		}
	}
	for (int k = 0; k < kBands; ++k)
	{
		reduction[k] = static_cast<float> (p_.bypass ? 0.0 : maxGr[k]);
		level[k] = static_cast<float> (maxLev[k]);
	}
}

template void Dsp::process<Steinberg::Vst::Sample32> (Steinberg::Vst::Sample32* const*, Steinberg::Vst::Sample32* const*,
                                                       int, int, float[kBands], float[kBands]);
template void Dsp::process<Steinberg::Vst::Sample64> (Steinberg::Vst::Sample64* const*, Steinberg::Vst::Sample64* const*,
                                                       int, int, float[kBands], float[kBands]);

} // namespace MultiComp
