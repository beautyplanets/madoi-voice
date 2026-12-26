// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace Gate {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kEnvMs = 10.0;    // キーの検出が下がる速さ
constexpr double kBypassMs = 10.0;
constexpr double kFloorDb = -120.0;
} // namespace

void Dsp::Coef::set (double hz, double sr)
{
	const double f = std::clamp (hz, 10.0, sr * 0.45);
	g = std::tan (kPi * f / sr);
	a1 = 1.0 / (1.0 + g * (g + 1.41421356237309505));
}

void Dsp::prepare (double sampleRate)
{
	sr_ = sampleRate > 0.0 ? sampleRate : 48000.0;
	envCoef_ = 1.0 - std::exp (-1000.0 / (kEnvMs * sr_));
	bypassStep_ = 1.0 / (kBypassMs * 0.001 * sr_);
	setParams (p_);
	reset ();
}

void Dsp::reset ()
{
	for (int c = 0; c < kMaxCh; ++c)
		hpf_[c] = lpf_[c] = Svf ();
	env_ = 0.0;
	active_ = false;
	holdLeft_ = 0;
	gainDb_ = p_.duck ? 0.0 : -p_.range;
	bypassMix_ = p_.bypass ? 1.0 : 0.0;
	listenMix_ = p_.listen ? 1.0 : 0.0;
}

void Dsp::setParams (const Params& p)
{
	p_ = p;
	hpfOn_ = p.keyHpf > kKeyHpfOff;
	lpfOn_ = p.keyLpf < kKeyLpfOff;
	if (hpfOn_)
		hpfC_.set (p.keyHpf, sr_);
	if (lpfOn_)
		lpfC_.set (p.keyLpf, sr_);
	// アタック / リリース = レンジの全部を動き切る時間(dB で直線)
	const double range = std::max (1.0, p.range);
	attackCoef_ = range / (std::max (0.01, p.attackMs) * 0.001 * sr_);
	releaseCoef_ = range / (std::max (0.01, p.releaseMs) * 0.001 * sr_);
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, T* const* key, int keyChannels, int numSamples,
                   float& reduction, float& level)
{
	const bool useExt = p_.external && key && keyChannels > 0;
	T* const* src = useExt ? key : in;
	const int kc = std::min (useExt ? keyChannels : numChannels, kMaxCh);
	const double openDb = p_.threshold, closeDb = p_.threshold - p_.hysteresis;
	const int holdSamples = static_cast<int> (p_.holdMs * 0.001 * sr_);
	const double lStep = 1.0 / (0.005 * sr_); // キー試聴の切り替え 5ms
	double maxRed = 0.0, maxLev = kFloorDb;
	double keyOut[kMaxCh] = {0.0, 0.0};
	for (int i = 0; i < numSamples; ++i)
	{
		// キー
		double peak = 0.0;
		for (int c = 0; c < kc; ++c)
		{
			double x = static_cast<double> (src[c][i]);
			double lp, hp;
			if (hpfOn_)
			{
				hpf_[c].run (x, hpfC_.g, hpfC_.a1, lp, hp);
				x = hp;
			}
			if (lpfOn_)
			{
				lpf_[c].run (x, lpfC_.g, lpfC_.a1, lp, hp);
				x = lp;
			}
			keyOut[c] = x;
			peak = std::max (peak, std::fabs (x));
		}
		env_ = peak > env_ ? peak : env_ + (peak - env_) * envCoef_;
		const double levDb = env_ > 1e-6 ? 20.0 * std::log10 (env_) : kFloorDb;
		maxLev = std::max (maxLev, levDb);

		// 働く / 戻る(ヒステリシスとホールド)
		if (levDb >= openDb)
		{
			active_ = true;
			holdLeft_ = holdSamples;
		}
		else if (active_ && levDb < closeDb)
		{
			if (holdLeft_ > 0)
				--holdLeft_;
			else
				active_ = false;
		}
		else if (active_)
			holdLeft_ = holdSamples; // 閉じるレベルより上にいる間はホールドを待たない

		// ゲイン(dB で直線に動かす)
		const bool lowered = p_.duck ? active_ : !active_;
		const double target = lowered ? -p_.range : 0.0;
		const double step = active_ ? attackCoef_ : releaseCoef_;
		if (gainDb_ < target)
			gainDb_ = std::min (target, gainDb_ + step);
		else if (gainDb_ > target)
			gainDb_ = std::max (target, gainDb_ - step);
		maxRed = std::max (maxRed, -gainDb_);
		double g = gainDb_ <= -79.9 ? 0.0 : std::pow (10.0, gainDb_ / 20.0);

		const double bTarget = p_.bypass ? 1.0 : 0.0;
		if (bypassMix_ != bTarget)
			bypassMix_ = bTarget > bypassMix_ ? std::min (1.0, bypassMix_ + bypassStep_)
			                                  : std::max (0.0, bypassMix_ - bypassStep_);
		g += (1.0 - g) * bypassMix_;
		const double lTarget = p_.listen && !p_.bypass ? 1.0 : 0.0;
		if (listenMix_ != lTarget)
			listenMix_ = lTarget > listenMix_ ? std::min (1.0, listenMix_ + lStep) : std::max (0.0, listenMix_ - lStep);

		for (int c = 0; c < numChannels; ++c)
		{
			const double y = static_cast<double> (in[c][i]) * g;
			const double k = keyOut[std::min (c, kc - 1)];
			out[c][i] = static_cast<T> (y + (k - y) * listenMix_);
		}
	}
	reduction = static_cast<float> (p_.bypass ? 0.0 : maxRed);
	level = static_cast<float> (maxLev);
}

template void Dsp::process<Steinberg::Vst::Sample32> (Steinberg::Vst::Sample32* const*, Steinberg::Vst::Sample32* const*,
                                                       int, Steinberg::Vst::Sample32* const*, int, int, float&, float&);
template void Dsp::process<Steinberg::Vst::Sample64> (Steinberg::Vst::Sample64* const*, Steinberg::Vst::Sample64* const*,
                                                       int, Steinberg::Vst::Sample64* const*, int, int, float&, float&);

} // namespace Gate
