// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace Leveler {

namespace {
constexpr double kPi = 3.14159265358979323846;
// 検出と包絡の定数(実測をもとに決めた値)
constexpr double kWeightHpHz = 200.0;
constexpr double kWeightShelfHz = 6000.0, kWeightShelfDb = -2.0;
constexpr double kDetectMs = 90.0;      // 検出レベルの時定数
constexpr double kFastAttackMs = 16.0;  // 速い包絡
constexpr double kFastReleaseMs = 880.0;
constexpr double kSlowMs = 1300.0;      // 遅い包絡(2 段)
constexpr double kSlowOffsetDb = -2.5;
constexpr double kSpeedRef = 400.0;     // 速さの基準(この値で上の時定数そのまま)
constexpr double kKeyMs = 1000.0;      // 音楽のレベルの時定数
constexpr double kTargetMs = 1000.0;   // 目標が音楽に寄るときの時定数
constexpr double kMusicFloorDb = -70.0;
constexpr double kBypassMs = 20.0;

inline double toDb (double ms) { return ms > 1e-20 ? 10.0 * std::log10 (ms) : -200.0; }
inline double coefFor (double ms, double perSec) { return 1.0 - std::exp (-1.0 / (ms * 0.001 * perSec)); }
} // namespace

void Dsp::Biquad::highpass (double hz, double sr)
{
	const double w = 2.0 * kPi * hz / sr, c = std::cos (w), s = std::sin (w);
	const double alpha = s / (2.0 * 0.70710678118654752);
	const double a0 = 1.0 + alpha;
	b0 = (1.0 + c) * 0.5 / a0;
	b1 = -(1.0 + c) / a0;
	b2 = b0;
	a1 = -2.0 * c / a0;
	a2 = (1.0 - alpha) / a0;
}

void Dsp::Biquad::highShelf (double hz, double gainDb, double sr)
{
	const double A = std::pow (10.0, gainDb / 40.0);
	const double w = 2.0 * kPi * hz / sr, c = std::cos (w), s = std::sin (w);
	const double alpha = s / 2.0 * std::sqrt (2.0); // S = 1
	const double sq = 2.0 * std::sqrt (A) * alpha;
	const double a0 = (A + 1) - (A - 1) * c + sq;
	b0 = A * ((A + 1) + (A - 1) * c + sq) / a0;
	b1 = -2.0 * A * ((A - 1) + (A + 1) * c) / a0;
	b2 = A * ((A + 1) + (A - 1) * c - sq) / a0;
	a1 = 2.0 * ((A - 1) - (A + 1) * c) / a0;
	a2 = ((A + 1) - (A - 1) * c - sq) / a0;
}

void Dsp::prepare (double sampleRate)
{
	sr_ = sampleRate > 0 ? sampleRate : 48000.0;
	for (Weighting* w : {&wIn_, &wKey_})
	{
		w->hp.highpass (kWeightHpHz, sr_);
		w->shelf.highShelf (kWeightShelfHz, kWeightShelfDb, sr_);
	}
	cIn_ = coefFor (kDetectMs, sr_);
	cKey_ = coefFor (kKeyMs, sr_);
	reset ();
}

void Dsp::reset ()
{
	wIn_.clear ();
	wKey_.clear ();
	msIn_ = msKey_ = 0.0;
	fast_ = -200.0;
	slow1_ = slow2_ = 0.0;
	primed_ = false;
	gainDb_ = 0.0;
	appliedLin_ = 1.0;
	bypassMix_ = p_.bypass ? 1.0 : 0.0;
	targetEff_ = p_.target;
	subPos_ = 0;
}

void Dsp::setParams (const Params& p)
{
	p_ = p;
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, T* const* key, int keyChannels, int numSamples,
                   Meter& m)
{
	const int nc = std::max (1, numChannels);
	const double inv = 1.0 / nc;
	const int kc = key ? std::max (1, keyChannels) : 0;
	const double kinv = kc ? 1.0 / kc : 0.0;
	const double subRate = sr_ / kSub;
	const double scale = std::max (0.05, p_.speedMs / kSpeedRef);
	const double cAtt = coefFor (kFastAttackMs * scale, subRate);
	const double cRel = coefFor (kFastReleaseMs * scale, subRate);
	const double cSlow = coefFor (kSlowMs * scale, subRate);
	const double slowOff = std::pow (10.0, kSlowOffsetDb / 10.0);
	const double amount = std::clamp (p_.amount, 0.0, 100.0) * 0.01;
	const double cTarget = coefFor (kTargetMs, subRate);
	const double cBypass = coefFor (kBypassMs, subRate);

	double inMax = -200.0, outMax = -200.0, rideMax = -1e9, rideMin = 1e9;
	bool active = false;
	double gStart = appliedLin_, gEnd = appliedLin_;
	int segStart = 0;

	auto finishSegment = [&] (int endExclusive) {
		// segStart〜endExclusive にゲインを直線でかける
		const int n = endExclusive - segStart;
		if (n <= 0)
			return;
		const double step = (gEnd - gStart) / n;
		double g = gStart;
		for (int i = segStart; i < endExclusive; ++i)
		{
			g += step;
			for (int c = 0; c < numChannels; ++c)
				out[c][i] = static_cast<T> (static_cast<double> (in[c][i]) * g);
		}
		segStart = endExclusive;
		gStart = gEnd;
	};

	for (int i = 0; i < numSamples; ++i)
	{
		double x = 0.0;
		for (int c = 0; c < numChannels; ++c)
			x += static_cast<double> (in[c][i]);
		x = wIn_.run (x * inv);
		msIn_ += (x * x - msIn_) * cIn_;
		if (kc)
		{
			double k = 0.0;
			for (int c = 0; c < kc; ++c)
				k += static_cast<double> (key[c][i]);
			k = wKey_.run (k * kinv);
			msKey_ += (k * k - msKey_) * cKey_;
		}

		if (++subPos_ < kSub)
			continue;
		subPos_ = 0;

		// ---- 16 サンプルごとの判断 ----
		const double lev = toDb (msIn_);
		inMax = std::max (inMax, lev);

		// 目標(音楽に寄せる)
		double target = p_.target;
		double musicDb = -200.0;
		if (kc)
		{
			musicDb = toDb (msKey_);
			if (musicDb > kMusicFloorDb && p_.musicFollow > 0.0)
				target += (musicDb + p_.musicOffset - p_.target) * (p_.musicFollow * 0.01);
		}
		targetEff_ += (target - targetEff_) * cTarget;
		m.musicLevel = static_cast<float> (std::max<double> (m.musicLevel, musicDb));

		// 補正(感度より小さい音では包絡も補正も動かさない)
		if (lev > p_.sensitivity)
		{
			active = true;
			if (!primed_)
			{
				fast_ = lev;
				slow1_ = slow2_ = msIn_;
				primed_ = true;
			}
			fast_ += (lev - fast_) * (lev > fast_ ? cAtt : cRel);
			slow1_ += (msIn_ - slow1_) * cSlow;
			slow2_ += (slow1_ - slow2_) * cSlow;
			const double det = std::max (fast_, toDb (slow2_ * slowOff));
			gainDb_ = std::clamp ((targetEff_ - det) * amount, -p_.rangeDown, p_.rangeUp);
		}
		// 範囲を狭めたときは、すぐ範囲内に戻す
		gainDb_ = std::clamp (gainDb_, -p_.rangeDown, p_.rangeUp);
		rideMax = std::max (rideMax, gainDb_);
		rideMin = std::min (rideMin, gainDb_);
		outMax = std::max (outMax, lev + gainDb_);

		bypassMix_ += ((p_.bypass ? 1.0 : 0.0) - bypassMix_) * cBypass;
		const double ride = std::pow (10.0, gainDb_ / 20.0);
		gEnd = ride + (1.0 - ride) * bypassMix_;
		appliedLin_ = gEnd;
		finishSegment (i + 1);
	}
	finishSegment (numSamples);

	m.inLevel = static_cast<float> (std::max<double> (m.inLevel, inMax));
	m.outLevel = static_cast<float> (std::max<double> (m.outLevel, outMax));
	if (rideMax < -1e8)
		rideMax = rideMin = gainDb_;
	m.rideMax = static_cast<float> (rideMax);
	m.rideMin = static_cast<float> (rideMin);
	m.rideLast = static_cast<float> (gainDb_);
	m.target = static_cast<float> (targetEff_);
	m.active = m.active || active;
}

template void Dsp::process<Steinberg::Vst::Sample32> (Steinberg::Vst::Sample32* const*, Steinberg::Vst::Sample32* const*,
                                                       int, Steinberg::Vst::Sample32* const*, int, int, Meter&);
template void Dsp::process<Steinberg::Vst::Sample64> (Steinberg::Vst::Sample64* const*, Steinberg::Vst::Sample64* const*,
                                                       int, Steinberg::Vst::Sample64* const*, int, int, Meter&);

} // namespace Leveler
