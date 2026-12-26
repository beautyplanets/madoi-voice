// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "pitchtrack.h"

#include <algorithm>
#include <cmath>

namespace Tune {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kFMin = 70.0, kFMax = 1000.0;
constexpr double kWinSec = 0.032, kHopSec = 0.0107;
constexpr double kDipThreshold = 0.15;  // 最初の谷とみなす深さ
constexpr double kMaxAperiodic = 0.35;  // これより浅い谷しか無ければ無声
constexpr double kPreferDouble = 0.75;  // 2 倍の周期の谷が、これを掛けた深さより深ければ、そちらを選ぶ
constexpr double kJumpOct = 0.6;        // これ以上の跳びは疑う
constexpr int kJumpConfirm = 3;
constexpr int kOnsetConfirm = 2;

void lowpass (double hz, double sr, double& b0, double& b1, double& b2, double& a1, double& a2)
{
	const double w = 2.0 * kPi * hz / sr, c = std::cos (w), s = std::sin (w);
	const double alpha = s / (2.0 * 0.70710678118654752);
	const double a0 = 1.0 + alpha;
	b0 = (1.0 - c) * 0.5 / a0;
	b1 = (1.0 - c) / a0;
	b2 = b0;
	a1 = -2.0 * c / a0;
	a2 = (1.0 - alpha) / a0;
}
} // namespace

void PitchTracker::prepare (double sampleRate)
{
	sr_ = sampleRate > 0 ? sampleRate : 48000.0;
	decim_ = std::max (1, static_cast<int> (std::lround (sr_ / 24000.0)));
	srD_ = sr_ / decim_;
	for (Biquad* b : {&lp1_, &lp2_})
		lowpass (std::min (4000.0, srD_ * 0.4), sr_, b->b0, b->b1, b->b2, b->a1, b->a2);
	win_ = static_cast<int> (kWinSec * srD_);
	hop_ = std::max (16, static_cast<int> (kHopSec * srD_));
	tMin_ = static_cast<int> (srD_ / kFMax);
	tMax_ = static_cast<int> (srD_ / kFMin) + 2;
	const int len = win_ + tMax_ + 2;
	fftN_ = 1;
	while (fftN_ < 2 * len)
		fftN_ <<= 1;
	fft_.init (fftN_);
	ring_.assign (len, 0.0f);
	re1_.assign (fftN_, 0.0f);
	im1_.assign (fftN_, 0.0f);
	re2_.assign (fftN_, 0.0f);
	im2_.assign (fftN_, 0.0f);
	frame_.assign (len, 0.0f);
	cmnd_.assign (tMax_ + 2, 1.0f);
	reset ();
}

void PitchTracker::reset ()
{
	std::fill (ring_.begin (), ring_.end (), 0.0f);
	lp1_.z1 = lp1_.z2 = lp2_.z1 = lp2_.z2 = 0.0;
	ringPos_ = sinceHop_ = filled_ = decimPos_ = 0;
	voiced_ = false;
	hz_ = period_ = 0.0;
	levelDb_ = -200.0;
	prevT_ = pendT_ = 0.0;
	pendCount_ = 0;
}

bool PitchTracker::push (float x)
{
	const double y = lp2_.run (lp1_.run (x));
	if (++decimPos_ < decim_)
		return false;
	decimPos_ = 0;
	ring_[ringPos_] = static_cast<float> (y);
	ringPos_ = (ringPos_ + 1) % static_cast<int> (ring_.size ());
	if (filled_ < static_cast<int> (ring_.size ()))
		++filled_;
	if (++sinceHop_ < hop_)
		return false;
	sinceHop_ = 0;
	if (filled_ < static_cast<int> (ring_.size ()))
		return false;
	analyze ();
	return true;
}

int PitchTracker::firstDip () const
{
	for (int k = tMin_; k < tMax_; ++k)
		if (cmnd_[k] < kDipThreshold)
		{
			while (k + 1 < tMax_ && cmnd_[k + 1] < cmnd_[k])
				++k;
			return k;
		}
	return -1;
}

int PitchTracker::localMin (double around) const
{
	const int lo = std::max (tMin_, static_cast<int> (around * 0.85));
	const int hi = std::min (tMax_ - 1, static_cast<int> (around * 1.15) + 1);
	if (hi <= lo)
		return -1;
	int best = lo;
	for (int k = lo + 1; k < hi; ++k)
		if (cmnd_[k] < cmnd_[best])
			best = k;
	return best;
}

double PitchTracker::refine (int t, double& value) const
{
	value = cmnd_[t];
	if (t <= 0 || t >= tMax_)
		return t;
	const double a = cmnd_[t - 1], b = cmnd_[t], c = cmnd_[t + 1];
	const double den = a - 2.0 * b + c;
	if (den <= 0.0)
		return t;
	const double off = std::clamp (0.5 * (a - c) / den, -0.5, 0.5);
	value = b - 0.25 * (a - c) * off;
	return t + off;
}

void PitchTracker::analyze ()
{
	const int len = static_cast<int> (ring_.size ());
	for (int i = 0; i < len; ++i)
		frame_[i] = ring_[(ringPos_ + i) % len];

	// 窓のエネルギー
	double e = 0.0;
	for (int j = 0; j < win_; ++j)
		e += static_cast<double> (frame_[j]) * frame_[j];
	levelDb_ = 10.0 * std::log10 (e / win_ + 1e-20);
	auto unvoiced = [this] {
		voiced_ = false;
		prevT_ = 0.0;
		pendCount_ = 0;
	};
	if (levelDb_ < silenceDb_)
	{
		unvoiced ();
		return;
	}

	// 相互相関 corr[τ] = Σ_{j<win} s[j] s[j+τ](FFT で)
	std::fill (re1_.begin (), re1_.end (), 0.0f);
	std::fill (im1_.begin (), im1_.end (), 0.0f);
	std::fill (re2_.begin (), re2_.end (), 0.0f);
	std::fill (im2_.begin (), im2_.end (), 0.0f);
	for (int i = 0; i < len; ++i)
		re1_[i] = frame_[i];
	for (int j = 0; j < win_; ++j)
		re2_[j] = frame_[j];
	fft_.forward (re1_.data (), im1_.data ());
	fft_.forward (re2_.data (), im2_.data ());
	// conj(B)·A の共役を順変換 → 逆変換の共役(実部だけ使う)
	for (int k = 0; k < fftN_; ++k)
	{
		const float ar = re1_[k], ai = im1_[k], br = re2_[k], bi = -im2_[k];
		const float pr = ar * br - ai * bi, pi = ar * bi + ai * br;
		re1_[k] = pr;
		im1_[k] = -pi;
	}
	fft_.forward (re1_.data (), im1_.data ());
	const double invN = 1.0 / fftN_;

	// 差分関数 → 累積平均で正規化(CMND)
	double eShift = 0.0; // Σ_{j<win} s[j+τ]^2
	for (int j = 0; j < win_; ++j)
		eShift += static_cast<double> (frame_[j]) * frame_[j];
	double cum = 0.0;
	cmnd_[0] = 1.0f;
	for (int t = 1; t <= tMax_ && t + win_ <= len; ++t)
	{
		eShift += static_cast<double> (frame_[t + win_ - 1]) * frame_[t + win_ - 1] -
		          static_cast<double> (frame_[t - 1]) * frame_[t - 1];
		const double corr = re1_[t] * invN;
		const double d = std::max (0.0, e + eShift - 2.0 * corr);
		cum += d;
		cmnd_[t] = static_cast<float> (cum > 0.0 ? d * t / cum : 1.0);
	}

	int t = firstDip ();
	if (t < 0)
	{
		t = tMin_;
		for (int k = tMin_ + 1; k < tMax_; ++k)
			if (cmnd_[k] < cmnd_[t])
				t = k;
		if (cmnd_[t] > kMaxAperiodic)
		{
			unvoiced ();
			return;
		}
	}

	// 候補: 1・2・3 倍の周期(2 倍音・3 倍音が強い声で、上に読み違えた分を戻す)
	struct Cand
	{
		double t, v;
	};
	Cand cand[4];
	int nc = 0;
	{
		double v;
		const double r = refine (t, v);
		cand[nc++] = {r, v};
	}
	for (int mult = 2; mult <= 3; ++mult)
	{
		const int k = localMin (static_cast<double> (t) * mult);
		if (k >= 0)
		{
			double v;
			const double r = refine (k, v);
			cand[nc++] = {r, v};
		}
	}
	Cand best = cand[0];
	if (nc > 1 && std::fabs (cand[1].t / cand[0].t - 2.0) < 0.3 && cand[1].v < best.v * kPreferDouble)
		best = cand[1];

	// 直前とのつながり
	if (prevT_ > 0.0 && std::fabs (std::log2 (best.t / prevT_)) > kJumpOct)
	{
		Cand all[5];
		int na = 0;
		for (int i = 0; i < nc; ++i)
			all[na++] = cand[i];
		if (t * 0.5 > tMin_)
		{
			const int k = localMin (t * 0.5);
			if (k >= 0)
			{
				double v;
				const double r = refine (k, v);
				all[na++] = {r, v};
			}
		}
		const Cand* closest = &all[0];
		for (int i = 1; i < na; ++i)
			if (std::fabs (std::log2 (all[i].t / prevT_)) < std::fabs (std::log2 (closest->t / prevT_)))
				closest = &all[i];
		if (std::fabs (std::log2 (closest->t / prevT_)) < 0.25 && closest->v < best.v + 0.15)
			best = *closest;
	}

	// それでも大きく跳んだら、続けて同じ所に出るまで待つ。声の出だし(直前が無声)も 2 回続くまで待つ
	const bool onset = prevT_ <= 0.0;
	if (onset || std::fabs (std::log2 (best.t / prevT_)) > kJumpOct)
	{
		if (pendCount_ > 0 && std::fabs (std::log2 (best.t / pendT_)) < 0.1)
			++pendCount_;
		else
		{
			pendT_ = best.t;
			pendCount_ = 1;
		}
		if (pendCount_ < (onset ? kOnsetConfirm : kJumpConfirm))
			return; // 直前の値のまま(出だしなら無声のまま)
	}
	pendCount_ = 0;
	prevT_ = best.t;
	voiced_ = true;
	hz_ = srD_ / best.t;
	period_ = sr_ / hz_;
}

} // namespace Tune
