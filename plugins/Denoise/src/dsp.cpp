// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include "rnnoise.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace Denoise {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr unsigned kWetSize = 4096;  // 48kHz に直した音の入れ物(2 のべき)
constexpr double kZeroCross = 32.0;  // 補間の片側の長さ(sinc の山の数)
constexpr double kKaiserBeta = 8.0;  // 阻止域 約 80dB
constexpr double kPassband = 0.92;   // 低い方のナイキスト周波数に対する、通す帯域の端
double besselI0 (double x)
{
	double sum = 1.0, term = 1.0;
	for (int k = 1; k < 40; ++k)
	{
		term *= (x / (2.0 * k)) * (x / (2.0 * k));
		sum += term;
	}
	return sum;
}
constexpr double kGateCloseMs = 150.0, kGateOpenMs = 5.0, kSmoothMs = 20.0;
inline double coefFor (double ms, double sr) { return 1.0 - std::exp (-1.0 / (ms * 0.001 * sr)); }
inline float toDb (double ms) { return ms > 1e-20 ? static_cast<float> (10.0 * std::log10 (ms)) : -200.0f; }
} // namespace

void Resampler::prepare (double ratio)
{
	const double low = std::min (1.0, ratio); // 低い方のナイキスト周波数(入力側を 1 とする)
	const double fc = kPassband * low;
	half_ = static_cast<int> (std::ceil (kZeroCross / low));
	const int taps = 2 * half_;
	table_.assign (static_cast<size_t> (kPhases + 1) * taps, 0.0f);
	const double norm = besselI0 (kKaiserBeta);
	for (int ph = 0; ph <= kPhases; ++ph)
	{
		float* row = &table_[static_cast<size_t> (ph) * taps];
		const double frac = static_cast<double> (ph) / kPhases;
		double sum = 0.0;
		std::vector<double> h (taps);
		for (int k = 0; k < taps; ++k)
		{
			const double t = (k - half_ + 1) - frac;
			const double w = t / half_;
			const double win = std::fabs (w) < 1.0 ? besselI0 (kKaiserBeta * std::sqrt (1.0 - w * w)) / norm : 0.0;
			const double a = kPi * fc * t;
			h[k] = win * (std::fabs (a) < 1e-9 ? 1.0 : std::sin (a) / a);
			sum += h[k];
		}
		for (int k = 0; k < taps; ++k)
			row[k] = static_cast<float> (h[k] / sum); // 直流の大きさを変えない
	}
}

double Resampler::read (const std::vector<float>& ring, unsigned mask, int64_t whole, double frac) const
{
	const int taps = 2 * half_;
	const double p = frac * kPhases;
	const int ph = std::min (kPhases - 1, static_cast<int> (p));
	const float t = static_cast<float> (p - ph);
	const float* a = &table_[static_cast<size_t> (ph) * taps];
	const float* b = a + taps;
	const unsigned start = static_cast<unsigned> (whole - half_ + 1);
	float acc = 0.0f;
	for (int k = 0; k < taps; ++k)
		acc += ring[(start + k) & mask] * (a[k] + (b[k] - a[k]) * t);
	return acc;
}

Dsp::Dsp () = default;

Dsp::~Dsp ()
{
	release ();
}

void Dsp::release ()
{
	for (DenoiseState* s : st_)
		if (s)
			rnnoise_destroy (s);
	st_.clear ();
}

void Dsp::prepare (double sampleRate, int maxChannels)
{
	sr_ = sampleRate > 0 ? sampleRate : 48000.0;
	rate_ = std::max<int64_t> (1, std::llround (sr_));
	native_ = rate_ == 48000;
	latency_ = 2 * kFrame;
	if (!native_)
	{
		const double r = sr_ / 48000.0;
		down_.prepare (1.0 / r);
		up_.prepare (r);
		// 枠にためる分と RNNoise の遅れ(960)に、2 回の補間が先に要る分を足す
		latency_ = static_cast<int> (std::ceil (r * (2 * kFrame + up_.half () + 2) + down_.half ())) + 1;
	}
	maxCh_ = std::max (1, maxChannels);
	release ();
	for (int c = 0; c < maxCh_; ++c)
		st_.push_back (rnnoise_create (nullptr));
	inFrame_.assign (maxCh_, std::vector<float> (kFrame, 0.0f));
	outFrame_.assign (maxCh_, std::vector<float> (kFrame, 0.0f));
	unsigned size = 1;
	while (size < static_cast<unsigned> (latency_ + 2 * down_.half () + 16))
		size <<= 1;
	ringMask_ = size - 1;
	dryRing_.assign (maxCh_, std::vector<float> (size, 0.0f));
	wet48_.assign (maxCh_, std::vector<float> (native_ ? 0 : kWetSize, 0.0f));
	reset ();
}

void Dsp::reset ()
{
	// RNNoise の状態は作り直す(前の音の影響を残さない)
	for (auto& s : st_)
	{
		if (s)
			rnnoise_destroy (s);
		s = rnnoise_create (nullptr);
	}
	for (auto& f : inFrame_)
		std::fill (f.begin (), f.end (), 0.0f);
	for (auto& f : outFrame_)
		std::fill (f.begin (), f.end (), 0.0f);
	for (auto& r : dryRing_)
		std::fill (r.begin (), r.end (), 0.0f);
	for (auto& r : wet48_)
		std::fill (r.begin (), r.end (), 0.0f);
	nIn_ = n48_ = 0;
	pos_ = 0;
	ringPos_ = 0;
	vad_ = 0.0f;
	holdLeft_ = 0.0;
	gateGain_ = 1.0;
	keep_ = std::pow (10.0, -p_.reductionDb / 20.0);
}

void Dsp::runFrame ()
{
	float v = 0.0f;
	float buf[kFrame];
	for (int c = 0; c < maxCh_; ++c)
	{
		// RNNoise は 16bit の大きさ(±32768)で考える
		float* f = inFrame_[c].data ();
		for (int i = 0; i < kFrame; ++i)
			buf[i] = f[i] * 32768.0f;
		const float vc = rnnoise_process_frame (st_[c], outFrame_[c].data (), buf);
		for (int i = 0; i < kFrame; ++i)
			outFrame_[c][i] *= (1.0f / 32768.0f);
		v = std::max (v, vc);
	}
	vad_ = v;
}

void Dsp::pushResampled ()
{
	// 48kHz の n48_ 番目は、元の n48_ × rate / 48000 番目。整数で数えるので、長く動かしてもずれない
	for (;;)
	{
		const int64_t num = n48_ * rate_;
		const int64_t whole = num / 48000;
		if (whole + down_.half () >= nIn_)
			return;
		const double frac = static_cast<double> (num % 48000) / 48000.0;
		for (int c = 0; c < maxCh_; ++c)
			inFrame_[c][pos_] = static_cast<float> (down_.read (dryRing_[c], ringMask_, whole, frac));
		++n48_;
		if (++pos_ == kFrame)
		{
			pos_ = 0;
			runFrame ();
			// RNNoise の出力は 480 遅れている。元の時刻の場所に置く
			const int64_t first = n48_ - 2 * kFrame;
			for (int c = 0; c < maxCh_; ++c)
				for (int k = 0; k < kFrame; ++k)
					wet48_[c][static_cast<unsigned> (first + k) & (kWetSize - 1)] = outFrame_[c][k];
		}
	}
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m)
{
	const int nc = std::min (numChannels, maxCh_);
	const double keepT = p_.bypass ? 1.0 : std::pow (10.0, -p_.reductionDb / 20.0);
	const double gateFloor = std::pow (10.0, -p_.gateDepthDb / 20.0);
	const double cKeep = coefFor (kSmoothMs, sr_);
	const double cClose = coefFor (kGateCloseMs, sr_), cOpen = coefFor (kGateOpenMs, sr_);
	const double holdSamples = p_.gateHoldMs * 0.001 * sr_;
	double eIn = 0.0, eOut = 0.0, eRem = 0.0;

	for (int i = 0; i < numSamples; ++i)
	{
		keep_ += (keepT - keep_) * cKeep;
		// ゲート(声らしさは枠ごと。保持の時間はサンプルで数える)
		bool open = true;
		if (!p_.bypass && p_.gateDepthDb > 0.0)
		{
			if (vad_ >= p_.vadThresh)
				holdLeft_ = holdSamples;
			else if (holdLeft_ > 0.0)
				holdLeft_ -= 1.0;
			open = holdLeft_ > 0.0;
		}
		const double gTarget = open ? 1.0 : gateFloor;
		gateGain_ += (gTarget - gateGain_) * (gTarget > gateGain_ ? cOpen : cClose);

		const unsigned w = ringPos_;
		const unsigned r = (ringPos_ - static_cast<unsigned> (latency_)) & ringMask_;
		int64_t wetWhole = 0;
		double wetFrac = 0.0;
		if (!native_)
		{
			for (int c = 0; c < maxCh_; ++c)
				dryRing_[c][w] = static_cast<float> (in[c < nc ? c : 0][i]);
			++nIn_;
			pushResampled ();
			// 今出すのは、元の nIn_ − 1 − latency_ 番目の音(最初の遅延の間は無音)
			const int64_t num = (nIn_ - 1 - latency_) * 48000;
			if (num >= 0)
			{
				wetWhole = num / rate_;
				wetFrac = static_cast<double> (num % rate_) / static_cast<double> (rate_);
			}
			else
				wetWhole = -1; // 使わない
		}
		for (int c = 0; c < nc; ++c)
		{
			const float x = static_cast<float> (in[c][i]);
			dryRing_[c][w] = x;
			const double dry = dryRing_[c][r];
			double wet = 0.0;
			if (native_)
				wet = outFrame_[c][pos_];
			else if (wetWhole >= 0)
				wet = up_.read (wet48_[c], kWetSize - 1, wetWhole, wetFrac);
			const double y = (wet + (dry - wet) * keep_) * gateGain_;
			eRem += (dry - y) * (dry - y);
			eIn += static_cast<double> (x) * x;
			eOut += y * y;
			if (native_)
				inFrame_[c][pos_] = x;
			out[c][i] = static_cast<T> (y);
		}
		if (native_)
			for (int c = nc; c < maxCh_; ++c)
				inFrame_[c][pos_] = inFrame_[0][pos_];
		for (int c = nc; c < numChannels; ++c)
			out[c][i] = out[0][i];
		ringPos_ = (ringPos_ + 1) & ringMask_;
		if (native_ && ++pos_ == kFrame)
		{
			pos_ = 0;
			runFrame ();
		}
	}
	const double n = std::max (1, numSamples * std::max (1, nc));
	m.inDb = toDb (eIn / n);
	m.outDb = toDb (eOut / n);
	m.removedDb = toDb (eRem / n);
	m.vad = vad_;
	m.gateDb = static_cast<float> (-20.0 * std::log10 (std::max (1e-6, gateGain_)));
}

template void Dsp::process<Steinberg::Vst::Sample32> (Steinberg::Vst::Sample32* const*, Steinberg::Vst::Sample32* const*,
                                                       int, int, Meter&);
template void Dsp::process<Steinberg::Vst::Sample64> (Steinberg::Vst::Sample64* const*, Steinberg::Vst::Sample64* const*,
                                                       int, int, Meter&);

} // namespace Denoise
