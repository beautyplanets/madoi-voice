// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace Comp {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kRmsMs = 10.0;    // RMS の平均時間
constexpr double kSmoothMs = 20.0; // メイクアップ・Mix の変化をなめらかに
constexpr double kBypassMs = 10.0;
constexpr double kFloorDb = -120.0;

double coefFor (double ms, double sr) { return 1.0 - std::exp (-1000.0 / (std::max (0.01, ms) * sr)); }
} // namespace

double gainReduction (double x, double threshold, double ratio, double knee)
{
	const double slope = 1.0 - 1.0 / std::max (1.0, ratio); // 0(1:1)〜 1(∞:1)
	const double over = x - threshold;
	if (knee > 0.0 && std::fabs (over) <= knee * 0.5)
	{
		const double t = over + knee * 0.5;
		return slope * t * t / (2.0 * knee);
	}
	return over > 0.0 ? slope * over : 0.0;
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
	hpf_[0] = hpf_[1] = Hpf ();
	ms_ = 0.0;
	gr_ = 0.0;
	makeupCur_ = makeupTarget_;
	mixCur_ = mixTarget_;
	bypassMix_ = p_.bypass ? 1.0 : 0.0;
}

void Dsp::setParams (const Params& p)
{
	p_ = p;
	attackCoef_ = coefFor (p.attackMs, sr_);
	releaseCoef_ = coefFor (p.releaseMs, sr_);
	makeupTarget_ = std::pow (10.0, p.makeup / 20.0);
	mixTarget_ = std::clamp (p.mix / 100.0, 0.0, 1.0);
	hpfOn_ = p.scHpf > kScHpfOff;
	if (hpfOn_)
	{
		const double f = std::min (p.scHpf, sr_ * 0.45);
		hpfG_ = std::tan (kPi * f / sr_);
		hpfK_ = 1.41421356237;
		hpfA1_ = 1.0 / (1.0 + hpfG_ * (hpfG_ + hpfK_));
	}
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, float& reduction, float& level)
{
	const int nc = std::min (numChannels, 2);
	double maxGr = 0.0, maxLev = kFloorDb;
	for (int i = 0; i < numSamples; ++i)
	{
		// 検出
		double det = 0.0;
		for (int c = 0; c < nc; ++c)
		{
			const double x = static_cast<double> (in[c][i]);
			const double s = hpfOn_ ? hpf_[c].run (x, hpfG_, hpfK_, hpfA1_) : x;
			det = p_.rms ? std::max (det, s * s) : std::max (det, std::fabs (s));
		}
		double levDb;
		if (p_.rms)
		{
			ms_ += (det - ms_) * rmsCoef_;
			// 正弦波でピークと同じ値になるように +3dB
			levDb = ms_ > 1e-12 ? 10.0 * std::log10 (ms_) + 3.0103 : kFloorDb;
		}
		else
			levDb = det > 1e-6 ? 20.0 * std::log10 (det) : kFloorDb;
		maxLev = std::max (maxLev, levDb);

		// 下げ幅(dB のまま追う)
		const double target = gainReduction (levDb, p_.threshold, p_.ratio, p_.knee);
		gr_ += (target - gr_) * (target > gr_ ? attackCoef_ : releaseCoef_);
		maxGr = std::max (maxGr, gr_);

		makeupCur_ += (makeupTarget_ - makeupCur_) * smoothCoef_;
		mixCur_ += (mixTarget_ - mixCur_) * smoothCoef_;
		const double wet = std::pow (10.0, -gr_ / 20.0) * makeupCur_;
		double g = 1.0 + (wet - 1.0) * mixCur_;

		// バイパスは 10ms でつなぐ
		const double bTarget = p_.bypass ? 1.0 : 0.0;
		if (bypassMix_ != bTarget)
			bypassMix_ = bTarget > bypassMix_ ? std::min (1.0, bypassMix_ + bypassStep_)
			                                  : std::max (0.0, bypassMix_ - bypassStep_);
		g += (1.0 - g) * bypassMix_;

		for (int c = 0; c < numChannels; ++c)
			out[c][i] = static_cast<T> (static_cast<double> (in[c][i]) * g);
	}
	reduction = static_cast<float> (p_.bypass ? 0.0 : maxGr);
	level = static_cast<float> (maxLev);
}

template void Dsp::process<Steinberg::Vst::Sample32> (Steinberg::Vst::Sample32* const*, Steinberg::Vst::Sample32* const*,
                                                       int, int, float&, float&);
template void Dsp::process<Steinberg::Vst::Sample64> (Steinberg::Vst::Sample64* const*, Steinberg::Vst::Sample64* const*,
                                                       int, int, float&, float&);

} // namespace Comp
