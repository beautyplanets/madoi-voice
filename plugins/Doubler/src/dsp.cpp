// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace Doubler {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kMaxDelaySec = 0.25;
constexpr double kSmoothMs = 60.0;      // 遅れ・定位・大きさの変更をなめらかに
constexpr double kMaxDepthMs = 25.0;    // 揺れの幅の上限
constexpr double kLenJitter = 0.3;      // 揺れの区間の長さのばらつき(±30%)
constexpr double kCentsPerSlope = 1731.234; // 1200 / ln 2

inline double coefFor (double ms, double sr) { return 1.0 - std::exp (-1.0 / (ms * 0.001 * sr)); }
} // namespace

void Dsp::Coef::set (double hz, double sr)
{
	const double f = std::clamp (hz, 10.0, sr * 0.45);
	g = std::tan (kPi * f / sr);
	a1 = 1.0 / (1.0 + g * (g + 1.41421356237309505));
}

double Dsp::Voice::nextRandom ()
{
	// xorshift32
	rng ^= rng << 13;
	rng ^= rng >> 17;
	rng ^= rng << 5;
	return (rng & 0xFFFFFF) / static_cast<double> (0x800000) - 1.0;
}

void Dsp::prepare (double sampleRate)
{
	sr_ = sampleRate > 0 ? sampleRate : 48000.0;
	uint32_t n = 1;
	while (n < static_cast<uint32_t> (kMaxDelaySec * sr_) + 8)
		n <<= 1;
	buf_.assign (n, 0.0f);
	mask_ = n - 1;
	setParams (p_);
	reset ();
}

void Dsp::reset ()
{
	std::fill (buf_.begin (), buf_.end (), 0.0f);
	writePos_ = 0;
	hp_ = lp_ = Svf ();
	static const uint32_t seeds[kMaxVoices] = {0x9E3779B9u, 0x85EBCA6Bu, 0xC2B2AE35u, 0x27D4EB2Fu};
	for (int v = 0; v < kMaxVoices; ++v)
	{
		Voice& vo = voice_[v];
		vo.rng = seeds[v];
		vo.a = vo.nextRandom ();
		vo.b = vo.nextRandom ();
		vo.pos = 0.0;
		vo.len = sr_ / std::max (0.05, p_.rateHz);
		vo.delay = -1.0; // 最初のブロックで目標値に合わせる
		vo.lastRead = 0.0;
		vo.cents = 0.0f;
		panLCur_[v] = panL_[v];
		panRCur_[v] = panR_[v];
	}
	wet_ = 0.0;
}

void Dsp::setParams (const Params& p)
{
	p_ = p;
	p_.voices = std::clamp (p_.voices, 1, kMaxVoices);
	hpOn_ = p_.lowCut > kLowCutOff;
	lpOn_ = p_.highCut < kHighCutOff;
	hpC_.set (p_.lowCut, sr_);
	lpC_.set (p_.highCut, sr_);

	// 定位(-1〜1)
	static const double layout[kMaxVoices][kMaxVoices] = {
	    {0.0, 0.0, 0.0, 0.0}, {-1.0, 1.0, 0.0, 0.0}, {-1.0, 0.0, 1.0, 0.0}, {-1.0, -1.0 / 3.0, 1.0 / 3.0, 1.0}};
	const double w = std::clamp (p_.width, 0.0, 100.0) * 0.01;
	for (int v = 0; v < kMaxVoices; ++v)
	{
		const double pos = layout[p_.voices - 1][v] * w;
		const double th = (pos + 1.0) * kPi * 0.25;
		panL_[v] = std::cos (th);
		panR_[v] = std::sin (th);
	}
}

double Dsp::read (double d) const
{
	// d サンプル前を 3 次(Hermite)補間で読む
	const double rp = static_cast<double> (writePos_) - d;
	const double fl = std::floor (rp);
	const double t = rp - fl;
	const uint32_t i = static_cast<uint32_t> (static_cast<int64_t> (fl)) & mask_;
	const double y0 = buf_[(i - 1) & mask_], y1 = buf_[i], y2 = buf_[(i + 1) & mask_], y3 = buf_[(i + 2) & mask_];
	const double c1 = 0.5 * (y2 - y0);
	const double c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3;
	const double c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
	return ((c3 * t + c2) * t + c1) * t + y1;
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, float* cents, float* delayMs)
{
	const int n = p_.voices;
	const double inv = 1.0 / std::max (1, numChannels);
	const double cs = coefFor (kSmoothMs, sr_);
	const double rate = std::max (0.05, p_.rateHz);
	// 揺れの幅: 平均的な区間(長さ 1/速さ 秒、振れ幅 1)で、いちばん速く動く所が「音程の揺れ」になるように
	// (振れ幅は区間ごとにでたらめなので、実際の揺れはこの 0〜2 倍くらいに散らばる)
	const double depthSec = std::min (kMaxDepthMs * 0.001, p_.pitchCents / kCentsPerSlope * 2.0 / (kPi * rate));
	const double depth = depthSec * sr_;
	const double wetTarget = p_.bypass ? 0.0 : std::pow (10.0, p_.levelDb / 20.0) / std::sqrt (static_cast<double> (n));
	const double maxDelay = static_cast<double> (mask_) - 4.0;

	double baseTarget[kMaxVoices];
	for (int v = 0; v < kMaxVoices; ++v)
	{
		const double off = p_.spreadMs * (v - 0.5 * (n - 1));
		baseTarget[v] = std::max (1.0 + depthSec * 1000.0, p_.delayMs + off) * 0.001 * sr_;
		if (voice_[v].delay < 0.0)
			voice_[v].delay = baseTarget[v];
	}

	for (int i = 0; i < numSamples; ++i)
	{
		double x = 0.0;
		for (int c = 0; c < numChannels; ++c)
			x += static_cast<double> (in[c][i]);
		x *= inv;
		double lp, hp;
		if (hpOn_)
		{
			hp_.run (x, hpC_.g, hpC_.a1, lp, hp);
			x = hp;
		}
		if (lpOn_)
		{
			lp_.run (x, lpC_.g, lpC_.a1, lp, hp);
			x = lp;
		}
		buf_[writePos_] = static_cast<float> (x);

		wet_ += (wetTarget - wet_) * cs;
		double sumL = 0.0, sumR = 0.0;
		for (int v = 0; v < n; ++v)
		{
			Voice& vo = voice_[v];
			vo.delay += (baseTarget[v] - vo.delay) * cs;
			const double u = vo.pos / vo.len;
			const double m = vo.a + (vo.b - vo.a) * (0.5 - 0.5 * std::cos (kPi * u));
			if ((vo.pos += 1.0) >= vo.len)
			{
				vo.pos -= vo.len;
				vo.a = vo.b;
				vo.b = vo.nextRandom ();
				vo.len = sr_ / rate * (1.0 + kLenJitter * vo.nextRandom ());
			}
			const double d = std::clamp (vo.delay + depth * m, 2.0, maxDelay);
			const double y = read (d);
			// 遅れが 1 サンプルあたり s 増えると、音程は (1 − s) 倍になる
			const double slope = d - vo.lastRead;
			vo.lastRead = d;
			if (i == numSamples - 1)
				vo.cents = static_cast<float> (1200.0 * std::log2 (std::max (0.5, 1.0 - slope)));
			panLCur_[v] += (panL_[v] - panLCur_[v]) * cs;
			panRCur_[v] += (panR_[v] - panRCur_[v]) * cs;
			sumL += y * panLCur_[v];
			sumR += y * panRCur_[v];
		}
		writePos_ = (writePos_ + 1) & mask_;

		if (numChannels >= 2)
		{
			out[0][i] = static_cast<T> (static_cast<double> (in[0][i]) + sumL * wet_);
			out[1][i] = static_cast<T> (static_cast<double> (in[1][i]) + sumR * wet_);
			for (int c = 2; c < numChannels; ++c)
				out[c][i] = in[c][i];
		}
		else if (numChannels == 1)
		{
			// モノラル: 左右の合計(定位の分の大きさは保つ)
			out[0][i] = static_cast<T> (static_cast<double> (in[0][i]) + (sumL + sumR) * 0.70710678 * wet_);
		}
	}
	for (int v = 0; v < kMaxVoices; ++v)
	{
		cents[v] = v < n ? voice_[v].cents : 0.0f;
		delayMs[v] = v < n ? static_cast<float> (voice_[v].lastRead * 1000.0 / sr_) : 0.0f;
	}
}

template void Dsp::process<Steinberg::Vst::Sample32> (Steinberg::Vst::Sample32* const*, Steinberg::Vst::Sample32* const*,
                                                       int, int, float*, float*);
template void Dsp::process<Steinberg::Vst::Sample64> (Steinberg::Vst::Sample64* const*, Steinberg::Vst::Sample64* const*,
                                                       int, int, float*, float*);

} // namespace Doubler
