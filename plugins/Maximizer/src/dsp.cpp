// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace Maximizer {

namespace {
constexpr double kSmoothMs = 20.0;
constexpr double kBypassMs = 10.0;
constexpr double kFloorDb = -120.0;

double coefFor (double ms, double sr) { return 1.0 - std::exp (-1000.0 / (std::max (0.01, ms) * sr)); }
} // namespace

void Dsp::prepare (double sampleRate)
{
	sr_ = sampleRate > 0.0 ? sampleRate : 48000.0;
	look_ = std::max (1, static_cast<int> (std::lround (kLookaheadMs * 0.001 * sr_)));
	smoothCoef_ = coefFor (kSmoothMs, sr_);
	bypassStep_ = 1.0 / (kBypassMs * 0.001 * sr_);
	box_.assign (static_cast<size_t> (look_), 1.0);
	for (int c = 0; c < kMaxCh; ++c)
	{
		wet_[c].assign (static_cast<size_t> (look_ + 1), 0.0);
		dry_[c].assign (static_cast<size_t> (look_ + 1), 0.0);
	}
	qVal_.assign (static_cast<size_t> (look_ + 2), 1.0);
	qIdx_.assign (static_cast<size_t> (look_ + 2), 0);
	setParams (p_);
	reset ();
}

void Dsp::reset ()
{
	std::fill (box_.begin (), box_.end (), 1.0);
	boxSum_ = static_cast<double> (look_);
	for (int c = 0; c < kMaxCh; ++c)
	{
		std::fill (wet_[c].begin (), wet_[c].end (), 0.0);
		std::fill (dry_[c].begin (), dry_[c].end (), 0.0);
	}
	qHead_ = qTail_ = 0;
	n_ = 0;
	pos_ = 0;
	env_ = 1.0;
	gainCur_ = gainTarget_;
	ceilCur_ = ceilTarget_;
	bypassMix_ = p_.bypass ? 1.0 : 0.0;
}

void Dsp::setParams (const Params& p)
{
	p_ = p;
	releaseCoef_ = coefFor (p.releaseMs, sr_);
	gainTarget_ = std::pow (10.0, (p.ceiling - p.threshold) / 20.0);
	ceilTarget_ = std::pow (10.0, p.ceiling / 20.0);
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, float& reduction, float& level)
{
	if (box_.empty ())
		prepare (sr_);
	const int nc = std::min (numChannels, kMaxCh);
	const int cap = look_ + 2;    // 単調キューの容量
	const int dlen = look_ + 1;   // 遅らせる長さ(look_ サンプル遅れ)
	double minGain = 1.0, maxIn = 0.0;
	for (int i = 0; i < numSamples; ++i)
	{
		gainCur_ += (gainTarget_ - gainCur_) * smoothCoef_;
		ceilCur_ += (ceilTarget_ - ceilCur_) * smoothCoef_;

		// 持ち上げて、必要なゲインを求める
		double peak = 0.0;
		const int w = pos_;
		for (int c = 0; c < nc; ++c)
		{
			const double x = static_cast<double> (in[c][i]);
			maxIn = std::max (maxIn, std::fabs (x));
			const double y = x * gainCur_;
			peak = std::max (peak, std::fabs (y));
			wet_[c][static_cast<size_t> (w)] = y;
			dry_[c][static_cast<size_t> (w)] = x;
		}
		const double req = peak > ceilCur_ ? ceilCur_ / peak : 1.0;

		// 直近 look_ + 1 サンプルの最小値(単調キュー)
		while (qTail_ != qHead_)
		{
			const int last = (qTail_ + cap - 1) % cap;
			if (qVal_[static_cast<size_t> (last)] < req)
				break;
			qTail_ = last;
		}
		qVal_[static_cast<size_t> (qTail_)] = req;
		qIdx_[static_cast<size_t> (qTail_)] = n_;
		qTail_ = (qTail_ + 1) % cap;
		while (qIdx_[static_cast<size_t> (qHead_)] < n_ - look_)
			qHead_ = (qHead_ + 1) % cap;
		const double held = qVal_[static_cast<size_t> (qHead_)];

		// 下がるのは即時、上がるのはリリース
		env_ = held < env_ ? held : env_ + (held - env_) * releaseCoef_;

		// look_ サンプルの移動平均
		const int b = static_cast<int> (n_ % look_);
		boxSum_ += env_ - box_[static_cast<size_t> (b)];
		box_[static_cast<size_t> (b)] = env_;
		if ((n_ & 0xFFFF) == 0) // 足し引きの誤差がたまらないように、ときどき計算し直す
		{
			boxSum_ = 0.0;
			for (double v : box_)
				boxSum_ += v;
		}
		const double g = std::min (1.0, boxSum_ / look_);
		minGain = std::min (minGain, g);

		// バイパスは 10ms でつなぐ(どちらも同じだけ遅れている)
		const double bTarget = p_.bypass ? 1.0 : 0.0;
		if (bypassMix_ != bTarget)
			bypassMix_ = bTarget > bypassMix_ ? std::min (1.0, bypassMix_ + bypassStep_)
			                                  : std::max (0.0, bypassMix_ - bypassStep_);

		const int r = (pos_ + 1) % dlen; // いちばん古い = look_ サンプル前
		for (int c = 0; c < numChannels; ++c)
		{
			const int src = c < nc ? c : 0;
			double y = wet_[src][static_cast<size_t> (r)] * g;
			y = std::clamp (y, -ceilCur_, ceilCur_);
			const double d = dry_[src][static_cast<size_t> (r)];
			out[c][i] = static_cast<T> (y + (d - y) * bypassMix_);
		}
		pos_ = r;
		++n_;
	}
	// 境界: 移動平均の端数で 1 をわずかに下回ることがあるので、0.01dB 未満は 0 にする
	const double grDb = -20.0 * std::log10 (std::max (1e-9, minGain));
	reduction = static_cast<float> (p_.bypass || grDb < 0.01 ? 0.0 : grDb);
	level = static_cast<float> (maxIn > 1e-6 ? 20.0 * std::log10 (maxIn) : kFloorDb);
}

template void Dsp::process<Steinberg::Vst::Sample32> (Steinberg::Vst::Sample32* const*, Steinberg::Vst::Sample32* const*,
                                                       int, int, float&, float&);
template void Dsp::process<Steinberg::Vst::Sample64> (Steinberg::Vst::Sample64* const*, Steinberg::Vst::Sample64* const*,
                                                       int, int, float&, float&);

} // namespace Maximizer
