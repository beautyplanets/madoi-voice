// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace Breath {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kHopSec = 0.01;
constexpr double kVoiceRefSec = 2.0;
constexpr double kAttackMs = 8.0, kReleaseMs = 25.0;
constexpr double kMaxHighDb = -3.0; // 4kHz 以上の割合がこれ以上ならサ行として外す
constexpr double kHannPower = 0.375;
constexpr double kNoiseAboveDb = 8.0;   // 雑音の大きさの目安より、これ以上大きい所だけ息の候補
constexpr double kNoiseRisePerFrame = 0.02; // 雑音の大きさの目安が上がる速さ(1 区間あたり dB = 2dB/秒)
constexpr double kNoiseFall = 0.3;

inline double coefFor (double ms, double sr) { return 1.0 - std::exp (-1.0 / (ms * 0.001 * sr)); }
} // namespace

void Dsp::prepare (double sampleRate)
{
	sr_ = sampleRate > 0 ? sampleRate : 48000.0;
	hop_ = std::max (64, static_cast<int> (std::lround (kHopSec * sr_)));
	win_ = 256;
	while (win_ < static_cast<int> (0.0213 * sr_))
		win_ <<= 1;
	delay_ = kLookahead * hop_ + win_ / 2 + hop_ / 2;
	fft_.init (win_);
	window_.resize (win_);
	for (int i = 0; i < win_; ++i)
		window_[i] = static_cast<float> (0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / win_));
	re_.assign (win_, 0.0f);
	im_.assign (win_, 0.0f);
	inRing_.assign (win_, 0.0f);
	const double binHz = sr_ / win_;
	auto bin = [&] (double hz) { return std::clamp (static_cast<int> (hz / binHz + 0.5), 1, win_ / 2); };
	bin100_ = bin (100.0);
	lo300_ = bin (300.0);
	hi8k_ = bin (std::min (8000.0, sr_ * 0.45));
	bin4k_ = bin (4000.0);
	unsigned n = 1;
	while (n < static_cast<unsigned> (delay_ + 16))
		n <<= 1;
	mask_ = n - 1;
	for (auto& d : delayLine_)
		d.assign (n, 0.0f);
	targetRing_.assign (n, 1.0f);
	tracker_.prepare (sr_);
	tracker_.setThresholdDb (-90.0);
	reset ();
}

void Dsp::reset ()
{
	tracker_.reset ();
	std::fill (inRing_.begin (), inRing_.end (), 0.0f);
	inPos_ = sinceHop_ = 0;
	for (auto& f : hist_)
		f = Frame ();
	frames_ = samples_ = 0;
	runBack_ = 0;
	voiceRef_ = -24.0;
	noiseDb_ = 0.0; // 最初の区間からすぐ下がる
	for (auto& d : delayLine_)
		std::fill (d.begin (), d.end (), 0.0f);
	std::fill (targetRing_.begin (), targetRing_.end (), 1.0f);
	gain_ = 1.0;
	newInfo_ = false;
}

void Dsp::analyzeFrame ()
{
	for (int i = 0; i < win_; ++i)
	{
		re_[i] = inRing_[(inPos_ + i) % win_] * window_[i];
		im_[i] = 0.0f;
	}
	double sumSq = 0.0;
	for (int i = 0; i < win_; ++i)
		sumSq += static_cast<double> (re_[i]) * re_[i];
	const double levelDb = 10.0 * std::log10 (sumSq / (win_ * kHannPower) + 1e-20);
	fft_.forward (re_.data (), im_.data ());

	double total = 0.0, high = 0.0, logSum = 0.0, linSum = 0.0;
	int count = 0;
	const int top = std::min (win_ / 2, static_cast<int> (16000.0 / (sr_ / win_)));
	for (int b = bin100_; b <= top; ++b)
	{
		const double p = static_cast<double> (re_[b]) * re_[b] + static_cast<double> (im_[b]) * im_[b];
		total += p;
		if (b >= bin4k_)
			high += p;
		if (b >= lo300_ && b <= hi8k_)
		{
			logSum += std::log (p + 1e-24);
			linSum += p;
			++count;
		}
	}
	const double flat = count > 0 && linSum > 0.0 ? std::exp (logSum / count) / (linSum / count) : 0.0;
	const double highDb = total > 0.0 ? 10.0 * std::log10 (high / total + 1e-12) : 0.0;

	Frame& f = frame (frames_);
	f.levelDb = static_cast<float> (levelDb);
	f.voiced = tracker_.voiced ();
	// 雑音の大きさの目安: 下がるときはすぐ、上がるときはゆっくり(区間のレベルの最小を追う)
	if (levelDb < noiseDb_)
		noiseDb_ += (levelDb - noiseDb_) * kNoiseFall;
	else
		noiseDb_ += std::min (levelDb - noiseDb_, kNoiseRisePerFrame);
	f.cand = !f.voiced && levelDb > p_.floorDb && levelDb > noiseDb_ + kNoiseAboveDb &&
	         levelDb < voiceRef_ - p_.marginDb &&
	         flat >= flatnessThreshold (p_.sens) && highDb < kMaxHighDb;
	if (f.voiced && levelDb > p_.floorDb)
		voiceRef_ += (levelDb - voiceRef_) * (1.0 - std::exp (-kHopSec / kVoiceRefSec));
	++frames_;

	// 先読みがそろった区間を判定する
	const long long k = frames_ - 1 - kLookahead;
	if (k >= 0)
		decide (k);
}

bool Dsp::filled (long long k)
{
	if (k < 0 || k >= frames_)
		return false;
	const Frame& f = frame (k);
	if (f.cand)
		return true;
	// 1 区間だけの途切れ(前後が候補)は埋める。ただし声の区間は埋めない
	return !f.voiced && k > 0 && k + 1 < frames_ && frame (k - 1).cand && frame (k + 1).cand;
}

void Dsp::decide (long long k)
{
	const bool c = filled (k);
	runBack_ = c ? std::min (runBack_ + 1, 10000) : 0;
	int fwd = 0;
	if (c)
		for (long long j = k + 1; j < k + kLookahead && filled (j); ++j)
			++fwd;
	const bool reduce = c && runBack_ + fwd >= kMinFrames;

	const Frame& f = frame (k);
	const double g = (reduce && !p_.bypass) ? std::pow (10.0, -p_.reductionDb / 20.0) : 1.0;
	// 区間 k が受け持つサンプル: 窓の中心 ± 区間の半分
	const long long end = static_cast<long long> (k + 1) * hop_;
	const long long center = end - win_ / 2;
	for (long long s = center - hop_ / 2; s < center + hop_ - hop_ / 2; ++s)
		if (s >= 0)
			targetRing_[static_cast<unsigned> (s) & mask_] = static_cast<float> (g);

	lastInfo_.levelDb = f.levelDb;
	lastInfo_.state = reduce ? 3 : (c ? 2 : (f.voiced ? 1 : 0));
	lastInfo_.voiceRefDb = static_cast<float> (voiceRef_);
	newInfo_ = true;
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m)
{
	const int nc = std::min (numChannels, kMaxChannels);
	const double inv = 1.0 / std::max (1, nc);
	const double cA = coefFor (kAttackMs, sr_), cR = coefFor (kReleaseMs, sr_);
	float reduceMax = 0.0f;
	for (int i = 0; i < numSamples; ++i)
	{
		double mono = 0.0;
		for (int c = 0; c < nc; ++c)
			mono += static_cast<double> (in[c][i]);
		mono *= inv;
		const unsigned w = static_cast<unsigned> (samples_) & mask_;
		for (int c = 0; c < nc; ++c)
			delayLine_[c][w] = static_cast<float> (in[c][i]);
		targetRing_[w] = 1.0f; // 判定が来るまでは下げない
		tracker_.push (static_cast<float> (mono));
		inRing_[inPos_] = static_cast<float> (mono);
		inPos_ = (inPos_ + 1) % win_;
		++samples_;
		if (++sinceHop_ >= hop_)
		{
			sinceHop_ = 0;
			analyzeFrame ();
		}
		// 遅れて出す
		const long long outIdx = samples_ - 1 - delay_;
		const unsigned r = static_cast<unsigned> (outIdx) & mask_;
		const double target = outIdx >= 0 ? targetRing_[r] : 1.0;
		gain_ += (target - gain_) * (target < gain_ ? cA : cR);
		reduceMax = std::max (reduceMax, static_cast<float> (-20.0 * std::log10 (std::max (1e-6, gain_))));
		const bool listen = p_.listen && !p_.bypass;
		for (int c = 0; c < nc; ++c)
		{
			const double x = outIdx >= 0 ? delayLine_[c][r] : 0.0;
			out[c][i] = static_cast<T> (listen ? x * (1.0 - gain_) : x * gain_);
		}
	}
	for (int c = nc; c < numChannels; ++c)
		for (int i = 0; i < numSamples; ++i)
			out[c][i] = out[0][i];
	m.reduceDb = reduceMax;
	m.hasFrame = newInfo_;
	if (newInfo_)
	{
		m.levelDb = lastInfo_.levelDb;
		m.state = lastInfo_.state;
		m.voiceRefDb = lastInfo_.voiceRefDb;
		newInfo_ = false;
	}
}

template void Dsp::process<Steinberg::Vst::Sample32> (Steinberg::Vst::Sample32* const*, Steinberg::Vst::Sample32* const*,
                                                       int, int, Meter&);
template void Dsp::process<Steinberg::Vst::Sample64> (Steinberg::Vst::Sample64* const*, Steinberg::Vst::Sample64* const*,
                                                       int, int, Meter&);

} // namespace Breath
