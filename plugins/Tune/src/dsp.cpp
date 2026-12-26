// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace Tune {

namespace {
constexpr double kMinDelayMs = 2.5;   // 読み位置の下限(これより書き込み位置に近づいたら跳ぶ)
constexpr double kMaxJumpMs = 16.5;   // 跳ぶ量の上限(最長周期 14.3ms × 1.15)
constexpr double kMinJumpMs = 4.0;    // 跳ぶ量の下限(短い周期は整数倍にする)
constexpr double kSearch = 0.15;      // 跳ぶ先を探す幅(周期に対する割合)
constexpr double kMatchMs = 2.0;      // 波形の似ている度合いを見る長さ
constexpr double kMinXfadeMs = 2.0;
constexpr double kHysteresis = 0.15;  // 寄せる先を変えるときのヒステリシス(半音)
constexpr double kFollowMs = 30.0;    // 寄せる速さがこれより遅いと、ビブラートはほぼ残して中心だけを寄せる
constexpr double kMinSmoothMs = 3.0;  // 補正量の最小のなめらかさ
constexpr double kRecenterRate = 0.002; // 無声のとき、読み位置を中央へ戻す速さ(サンプル/サンプル)

inline double coefFor (double ms, double sr) { return 1.0 - std::exp (-1.0 / (std::max (0.01, ms) * 0.001 * sr)); }
} // namespace

void Dsp::prepare (double sampleRate, int maxChannels)
{
	sr_ = sampleRate > 0 ? sampleRate : 48000.0;
	maxCh_ = std::max (1, maxChannels);
	tracker_.prepare (sr_);
	center_.prepare (tracker_.hopMs ());
	minDelay_ = kMinDelayMs * 0.001 * sr_;
	maxDelay_ = minDelay_ + (kMaxJumpMs + 1.0) * 0.001 * sr_;
	centerDelay_ = std::round (0.5 * (minDelay_ + maxDelay_)); // 整数にして、補正しないときは元の音をそのまま出す
	minJump_ = kMinJumpMs * 0.001 * sr_;
	uint32_t n = 1;
	while (n < static_cast<uint32_t> (maxDelay_ * 2.0 + sr_ * 0.01))
		n <<= 1;
	mask_ = n - 1;
	buf_.assign (maxCh_, std::vector<float> (n, 0.0f));
	mono_.assign (n, 0.0f);
	reset ();
}

void Dsp::reset ()
{
	for (auto& b : buf_)
		std::fill (b.begin (), b.end (), 0.0f);
	std::fill (mono_.begin (), mono_.end (), 0.0f);
	writePos_ = 0;
	tracker_.reset ();
	delay_ = centerDelay_;
	xLeft_ = xLen_ = 0;
	center_.reset ();
	period_ = 0.0;
	voiced_ = false;
	inNote_ = 0.0;
	target_ = -1.0;
	corr_ = corrSmooth_ = 0.0;
	ratio_ = 1.0;
}

void Dsp::setParams (const Params& p)
{
	p_ = p;
	tracker_.setThresholdDb (p_.sensitivity);
}

double Dsp::readAt (int ch, double d) const
{
	const std::vector<float>& b = buf_[ch];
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

// d1 と d2 の位置から、これから読む len サンプルの似ている度合い(正規化相互相関)
double Dsp::similarity (double d1, double d2, int len) const
{
	const int64_t a = static_cast<int64_t> (writePos_) - static_cast<int64_t> (std::lround (d1));
	const int64_t b = static_cast<int64_t> (writePos_) - static_cast<int64_t> (std::lround (d2));
	double xy = 0.0, xx = 0.0, yy = 0.0;
	for (int k = 0; k < len; ++k)
	{
		const double x = mono_[static_cast<uint32_t> (a + k) & mask_];
		const double y = mono_[static_cast<uint32_t> (b + k) & mask_];
		xy += x * y;
		xx += x * x;
		yy += y * y;
	}
	return xy / std::sqrt (xx * yy + 1e-20);
}

void Dsp::onDetect ()
{
	voiced_ = tracker_.voiced ();
	if (!voiced_)
	{
		corr_ = 0.0;
		target_ = -1.0;
		center_.reset ();
		return;
	}
	period_ = tracker_.periodSamples ();
	inNote_ = 69.0 + 12.0 * std::log2 (tracker_.hz () / p_.refHz);

	const double center = center_.push (inNote_);
	if (center_.newNote ())
		target_ = -1.0; // 寄せる先も選び直す

	// スケール内で、音の中心にいちばん近い音(今の寄せる先はヒステリシスで優先)
	const unsigned mask = scaleMask (p_.scale);
	auto inScale = [&] (int note) { return (mask >> (((note - p_.key) % 12 + 12) % 12)) & 1u; };
	int best = -1;
	double bestDist = 1e9;
	const int base = static_cast<int> (std::floor (center));
	for (int nn = base - 6; nn <= base + 7; ++nn)
		if (inScale (nn) && std::fabs (nn - center) < bestDist)
		{
			bestDist = std::fabs (nn - center);
			best = nn;
		}
	if (target_ >= 0.0 && inScale (static_cast<int> (target_)) &&
	    std::fabs (target_ - center) <= bestDist + kHysteresis)
		best = static_cast<int> (target_);
	target_ = best;
	// 寄せる速さが「すぐ」に近いほど今の音程そのものを、遅いほど音の中心だけを寄せる(ビブラートが残る)
	const double follow = std::exp (-p_.retuneMs / kFollowMs);
	corr_ = (target_ - (center + (inNote_ - center) * follow)) * (p_.amount * 0.01);
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m)
{
	const int nc = std::min (numChannels, maxCh_);
	const double inv = 1.0 / std::max (1, numChannels);
	const double cSmooth = coefFor (std::max (kMinSmoothMs, p_.retuneMs), sr_);
	const int matchLen = static_cast<int> (kMatchMs * 0.001 * sr_);

	for (int i = 0; i < numSamples; ++i)
	{
		double x = 0.0;
		for (int c = 0; c < numChannels; ++c)
			x += static_cast<double> (in[c][i]);
		x *= inv;
		for (int c = 0; c < nc; ++c)
			buf_[c][writePos_] = static_cast<float> (in[c][i]);
		mono_[writePos_] = static_cast<float> (x);
		writePos_ = (writePos_ + 1) & mask_;
		if (tracker_.push (static_cast<float> (x)))
			onDetect ();

		const double want = p_.bypass ? 0.0 : corr_;
		corrSmooth_ += (want - corrSmooth_) * cSmooth;
		ratio_ = std::exp2 (corrSmooth_ / 12.0);

		// 読み位置を進める(ratio > 1 なら書き込み位置に近づく = 音程が上がる)
		delay_ += 1.0 - ratio_;
		if (xLeft_ > 0)
			xDelay_ += 1.0 - ratio_;
		else if ((!voiced_ || p_.bypass) && std::fabs (ratio_ - 1.0) < 1e-3)
			delay_ += std::clamp (centerDelay_ - delay_, -kRecenterRate, kRecenterRate);

		// 範囲を外れたら、周期の整数倍だけ跳ぶ
		if (xLeft_ == 0 && (delay_ < minDelay_ || delay_ > maxDelay_))
		{
			const double per = period_ > 0.0 ? period_ : 0.005 * sr_;
			const double jump = per * std::ceil (minJump_ / per);
			const double aim = delay_ < minDelay_ ? delay_ + jump : delay_ - jump;
			const int range = static_cast<int> (per * kSearch);
			double bestD = aim, bestS = -2.0;
			for (int k = -range; k <= range; ++k)
			{
				const double d = aim + k;
				if (d < matchLen + 2.0 || d > static_cast<double> (mask_) - 4.0)
					continue;
				const double s = similarity (delay_, d, matchLen);
				if (s > bestS)
				{
					bestS = s;
					bestD = d;
				}
			}
			xDelay_ = std::clamp (bestD, minDelay_ * 0.5, maxDelay_ + per);
			xLen_ = xLeft_ = std::max (static_cast<int> (kMinXfadeMs * 0.001 * sr_), static_cast<int> (per));
		}

		if (xLeft_ > 0)
		{
			const double t = 1.0 - static_cast<double> (xLeft_) / xLen_;
			const double g = 0.5 - 0.5 * std::cos (3.14159265358979323846 * t); // 跳んだ先の重み
			for (int c = 0; c < nc; ++c)
				out[c][i] = static_cast<T> (readAt (c, delay_) * (1.0 - g) + readAt (c, xDelay_) * g);
			if (--xLeft_ == 0)
				delay_ = xDelay_;
		}
		else
			for (int c = 0; c < nc; ++c)
				out[c][i] = static_cast<T> (readAt (c, delay_));
		for (int c = nc; c < numChannels; ++c)
			out[c][i] = out[0][i];
	}

	m.voiced = voiced_;
	m.inNote = voiced_ ? static_cast<float> (inNote_) : 0.0f;
	m.outNote = voiced_ ? static_cast<float> (inNote_ + corrSmooth_) : 0.0f;
	m.target = voiced_ && target_ >= 0.0 ? static_cast<float> (target_) : 0.0f;
	m.cents = static_cast<float> (corrSmooth_ * 100.0);
}

template void Dsp::process<Steinberg::Vst::Sample32> (Steinberg::Vst::Sample32* const*, Steinberg::Vst::Sample32* const*,
                                                       int, int, Meter&);
template void Dsp::process<Steinberg::Vst::Sample64> (Steinberg::Vst::Sample64* const*, Steinberg::Vst::Sample64* const*,
                                                       int, int, Meter&);

} // namespace Tune
