// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include <algorithm>
#include <complex>

namespace DeEsser {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kSqrtHalf = 0.70710678118654752440;
constexpr double kFloorDb = -80.0; // 帯域がこれより小さければ下げない(無音で暴れないように)

inline double toDb (double a) { return 20.0 * std::log10 (a + 1e-12); }
} // namespace

double widthToR (double octaves)
{
	const double w = std::pow (2.0, octaves);
	const double q = std::sqrt (w) / (w - 1.0);
	return 0.5 / q;
}

double computeReduction (double over, double range)
{
	constexpr double kKnee = 6.0;
	constexpr double kSlope = 1.0 - 1.0 / 5.0;
	double r;
	if (over <= -kKnee * 0.5)
		r = 0.0;
	else if (over < kKnee * 0.5)
	{
		const double t = over + kKnee * 0.5;
		r = kSlope * t * t / (2.0 * kKnee);
	}
	else
		r = kSlope * over;
	return std::min (r, range);
}

double responseDb (double hz, const Params& p, double gain, double sampleRate)
{
	if (p.mode == kModeWide)
		return toDb (gain);
	// 双一次変換と同じ周波数の歪みを入れて、実際のデジタルフィルタに合わせる
	const double nyq = sampleRate * 0.5;
	const double f = std::min (hz, nyq * 0.999);
	const double fc = std::min (p.freq, nyq * 0.95);
	const double w = std::tan (kPi * f / sampleRate) / std::tan (kPi * fc / sampleRate);
	const std::complex<double> s (0.0, w);
	const double r = p.shape == kShapeBell ? widthToR (p.width) : kSqrtHalf;
	const std::complex<double> den = s * s + 2.0 * r * s + 1.0;
	std::complex<double> h;
	if (p.shape == kShapeBell)
		h = 1.0 + (gain - 1.0) * (2.0 * r * s / den);
	else
	{
		// 2 次のハイシェルフ(Q = 0.707、行き過ぎがない)。カットオフは f·√M(M = √gain)
		const double m = std::sqrt (gain);
		const double fs2 = std::min (p.freq * std::sqrt (m), nyq * 0.95);
		const std::complex<double> s2 (0.0, std::tan (kPi * f / sampleRate) / std::tan (kPi * fs2 / sampleRate));
		h = (gain * s2 * s2 + m * 2.0 * kSqrtHalf * s2 + 1.0) / (s2 * s2 + 2.0 * kSqrtHalf * s2 + 1.0);
	}
	return toDb (std::abs (h));
}

void Dsp::prepare (double sampleRate)
{
	sr_ = sampleRate > 0 ? sampleRate : 48000.0;
	attack_ = 1.0 - std::exp (-1.0 / (0.001 * sr_));
	bypassStep_ = 1.0 / (0.010 * sr_ / 1.0);
	smooth_ = 1.0 - std::exp (-static_cast<double> (kSub) / (0.020 * sr_));
	freqCur_ = target_.freq;
	widthCur_ = target_.width;
	bypassMix_ = target_.bypass ? 1.0 : 0.0;
	reset ();
	updateCoefficients ();
}

void Dsp::reset ()
{
	s1_[0] = s1_[1] = s2_[0] = s2_[1] = 0.0;
	a1_[0] = a1_[1] = a2_[0] = a2_[1] = 0.0;
	envBand_ = envFull_ = 0.0;
}

void Dsp::updateCoefficients ()
{
	freqCur_ += (target_.freq - freqCur_) * smooth_;
	widthCur_ += (target_.width - widthCur_) * smooth_;
	const double fc = std::min (freqCur_, sr_ * 0.45);
	g_ = std::tan (kPi * fc / sr_);
	r_ = target_.shape == kShapeBell ? widthToR (widthCur_) : kSqrtHalf;
	h_ = 1.0 / (1.0 + 2.0 * r_ * g_ + g_ * g_);
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, float& maxReduction,
                   float& maxLevel)
{
	const Params& p = target_;
	const int nch = std::min (numChannels, 2);
	const double release = 1.0 - std::exp (-1.0 / (p.releaseMs * 0.001 * sr_));
	const bool bell = p.shape == kShapeBell;
	const bool wide = p.mode == kModeWide;
	const bool relative = p.detect == kDetectRelative;
	const double bypassTarget = p.bypass ? 1.0 : 0.0;
	double maxRed = 0.0, maxLev = -200.0;

	for (int start = 0; start < numSamples; start += kSub)
	{
		updateCoefficients ();
		const int end = std::min (numSamples, start + kSub);
		for (int i = start; i < end; ++i)
		{
			double x[2] = {0, 0}, sc[2] = {0, 0};
			double aBand = 0.0, aFull = 0.0;
			for (int c = 0; c < nch; ++c)
			{
				x[c] = static_cast<double> (in[c][i]);
				const double hp = (x[c] - (2.0 * r_ + g_) * s1_[c] - s2_[c]) * h_;
				const double v1 = g_ * hp;
				const double bp = v1 + s1_[c];
				s1_[c] = bp + v1;
				const double v2 = g_ * bp;
				const double lp = v2 + s2_[c];
				s2_[c] = lp + v2;
				(void) lp;
				const double det = bell ? 2.0 * r_ * bp : hp; // ベル: 中心で 1 のバンドパス、ハイ: 2 次ハイパス
				sc[c] = det;
				aBand = std::max (aBand, std::fabs (det));
				aFull = std::max (aFull, std::fabs (x[c]));
			}
			envBand_ += (aBand - envBand_) * (aBand > envBand_ ? attack_ : release);
			envFull_ += (aFull - envFull_) * (aFull > envFull_ ? attack_ : release);

			const double bandDb = toDb (envBand_);
			double level = relative ? bandDb - toDb (envFull_) : bandDb;
			if (relative && envFull_ < 1e-6)
				level = -60.0;
			double red = bandDb > kFloorDb ? computeReduction (level - p.threshold, p.range) : 0.0;
			const double gain = red > 0.0 ? std::pow (10.0, -red / 20.0) : 1.0;
			maxRed = std::max (maxRed, red);
			maxLev = std::max (maxLev, level);

			// バイパスへのクロスフェード
			if (bypassMix_ != bypassTarget)
				bypassMix_ = bypassTarget > bypassMix_ ? std::min (bypassTarget, bypassMix_ + bypassStep_)
				                                       : std::max (bypassTarget, bypassMix_ - bypassStep_);

			// ハイの下げ: 2 次のハイシェルフ。カットオフを下げ幅に合わせて動かす(中点が f に来る)
			double ga = 0.0, ha = 0.0, m = 1.0;
			if (!bell && !wide)
			{
				m = std::sqrt (gain);
				const double fc = std::min (freqCur_ * std::sqrt (m), sr_ * 0.45);
				ga = std::tan (kPi * fc / sr_);
				ha = 1.0 / (1.0 + 2.0 * kSqrtHalf * ga + ga * ga);
			}

			for (int c = 0; c < nch; ++c)
			{
				double y;
				if (wide)
					y = gain * x[c];
				else if (bell)
					y = x[c] + (gain - 1.0) * sc[c];
				else
				{
					const double hp = (x[c] - (2.0 * kSqrtHalf + ga) * a1_[c] - a2_[c]) * ha;
					const double v1 = ga * hp;
					const double bp = v1 + a1_[c];
					a1_[c] = bp + v1;
					const double v2 = ga * bp;
					const double lp = v2 + a2_[c];
					a2_[c] = lp + v2;
					y = lp + m * 2.0 * kSqrtHalf * bp + gain * hp;
				}
				double o = y;
				if (p.listen == kListenRemoved)
					o = x[c] - y;
				else if (p.listen == kListenSidechain)
					o = sc[c];
				o += (x[c] - o) * bypassMix_;
				out[c][i] = static_cast<T> (o);
			}
		}
	}
	// 無音が続いたときの非正規化数を避ける
	for (int c = 0; c < 2; ++c)
	{
		if (std::fabs (s1_[c]) < 1e-20) s1_[c] = 0.0;
		if (std::fabs (s2_[c]) < 1e-20) s2_[c] = 0.0;
		if (std::fabs (a1_[c]) < 1e-20) a1_[c] = 0.0;
		if (std::fabs (a2_[c]) < 1e-20) a2_[c] = 0.0;
	}
	if (envBand_ < 1e-20) envBand_ = 0.0;
	if (envFull_ < 1e-20) envFull_ = 0.0;

	// 余ったチャンネル(モノラル入力→ステレオ出力などは呼び出し側で揃える)
	maxReduction = static_cast<float> (p.bypass ? 0.0 : maxRed);
	maxLevel = static_cast<float> (maxLev);
}

template void Dsp::process<float> (float* const*, float* const*, int, int, float&, float&);
template void Dsp::process<double> (double* const*, double* const*, int, int, float&, float&);

} // namespace DeEsser
