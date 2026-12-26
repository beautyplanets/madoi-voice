// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include "pluginterfaces/vst/vsttypes.h"

#include <algorithm>
#include <cmath>

namespace Harmony {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kTrackCenterMs = 16.0;      // 検出結果が表す時刻(検出の窓 32ms の中心)
constexpr double kSwitchFadeMs = 5.0;
constexpr double kMaxPeriodMs = Tune::kMarkMaxPeriodMs;
constexpr double kUnvoicedMs = Tune::kMarkUnvoicedMs;
constexpr double kRatioSmoothMs = 15.0;
constexpr double kGainSmoothMs = 20.0;
constexpr double kAnchorHold = 0.7;             // 前のスケールの音のままにする範囲(半音)
constexpr double kHumanDelayMs[kVoices] = {12.0, 20.0};
constexpr double kHumanCents = 8.0;
constexpr double kDetuneSec = 0.25;             // 揺れの目標を変える間隔
constexpr double kDetuneSmoothSec = 0.5;
constexpr double kMaxHumanDelayMs = 30.0;

inline double coefFor (double ms, double sr) { return 1.0 - std::exp (-1.0 / (ms * 0.001 * sr)); }
inline bool inScale (unsigned mask, int key, int note) { return (mask >> (((note - key) % 12 + 12) % 12)) & 1u; }
} // namespace

double Dsp::harmonySemitones (double inNote, int key, int scale, int interval, double& anchor)
{
	if (interval == kIntervalOff)
		return 0.0;
	const unsigned mask = scaleMask (scale);
	if (mask == 0xFFF)
	{
		anchor = std::floor (inNote + 0.5);
		return intervalSemitones (interval);
	}
	int n;
	const int a = static_cast<int> (std::lround (anchor));
	if (anchor >= 0.0 && std::fabs (inNote - a) < kAnchorHold && inScale (mask, key, a))
		n = a;
	else
	{
		// いちばん近いスケールの音(同じ距離なら下)
		const int base = static_cast<int> (std::floor (inNote));
		n = base;
		double best = 1e9;
		for (int c = base - 2; c <= base + 3; ++c)
			if (inScale (mask, key, c) && std::fabs (inNote - c) < best - 1e-9)
			{
				best = std::fabs (inNote - c);
				n = c;
			}
	}
	anchor = n;
	const int steps = intervalSteps (interval);
	const int dir = steps > 0 ? 1 : -1;
	int t = n;
	for (int k = 0; k < std::abs (steps); ++k)
	{
		t += dir;
		while (!inScale (mask, key, t))
			t += dir;
	}
	return static_cast<double> (t - n);
}

void Dsp::prepare (double sampleRate, int maxChannels)
{
	sr_ = sampleRate > 0 ? sampleRate : 48000.0;
	maxCh_ = std::max (1, maxChannels);
	tracker_.prepare (sr_);
	latency_ = wantLatency_ = windowToLatency (p_.windowMs, sr_);
	uint32_t n = 1;
	while (n < static_cast<uint32_t> (sr_ * 0.25)) // 遅延 80ms + 周期 3 つ分 + 粒の幅
		n <<= 1;
	mask_ = n - 1;
	dry_.assign (maxCh_, std::vector<float> (n, 0.0f));
	mono_.assign (n, 0.0f);
	uint32_t d = 1;
	while (d < static_cast<uint32_t> (sr_ * kMaxHumanDelayMs * 0.001 + 4))
		d <<= 1;
	delayMask_ = d - 1;
	for (int v = 0; v < kVoices; ++v)
	{
		voices_[v].ola.assign (n, 0.0f);
		voices_[v].grain.prepare (sr_);
		voices_[v].delay.assign (d, 0.0f);
		voices_[v].rng = 12345u + 7919u * static_cast<uint32_t> (v);
	}
	marks_.prepare (sr_, mask_);
	center_.prepare (tracker_.hopMs ());
	reset ();
}

void Dsp::reset ()
{
	for (auto& b : dry_)
		std::fill (b.begin (), b.end (), 0.0f);
	std::fill (mono_.begin (), mono_.end (), 0.0f);
	tracker_.reset ();
	now_ = 0;
	marks_.reset ();
	center_.reset ();
	for (auto& v : voices_)
	{
		std::fill (v.ola.begin (), v.ola.end (), 0.0f);
		std::fill (v.delay.begin (), v.delay.end (), 0.0f);
		v.delayPos = 0;
		v.grain.reset ();
		v.ratio = v.ratioTarget = 1.0;
		v.anchor = -1.0;
		v.nextSynth = -static_cast<double> (latency_);
		v.detune = v.detuneTarget = 0.0;
		v.gain = 0.0;
		v.note = 0.0;
	}
	voiced_ = appliedVoiced_ = false;
	inNote_ = 0.0;
	detuneTimer_ = 0;
	pending_.clear ();
	fade_ = 1.0;
	dryGain_ = p_.bypass ? 1.0 : (p_.dryDb <= kDryOffDb ? 0.0 : std::pow (10.0, p_.dryDb / 20.0));
}

void Dsp::setParams (const Params& p)
{
	p_ = p;
	tracker_.setThresholdDb (p_.sensitivity);
	marks_.setSensitivity (p_.sensitivity);
	wantLatency_ = windowToLatency (p_.windowMs, sr_);
}

void Dsp::switchLatency (int latency)
{
	latency_ = latency;
	const int64_t u = now_ - 1 - latency_;
	for (auto& v : voices_)
	{
		std::fill (v.ola.begin (), v.ola.end (), 0.0f);
		v.nextSynth = static_cast<double> (u);
	}
	pending_.clear ();
}

float Dsp::monoAt (double pos) const
{
	const double fl = std::floor (pos);
	const double t = pos - fl;
	// 3 次補間(直線だと、位置の端数によって高い音が弱くなる)
	const uint32_t i = static_cast<uint32_t> (static_cast<int64_t> (fl));
	const double y0 = mono_[(i - 1) & mask_], y1 = mono_[i & mask_], y2 = mono_[(i + 1) & mask_], y3 = mono_[(i + 2) & mask_];
	const double c1 = 0.5 * (y2 - y0);
	const double c2 = y0 - 2.5 * y1 + 2.0 * y2 - 0.5 * y3;
	const double c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2);
	return static_cast<float> (((c3 * t + c2) * t + c1) * t + y1);
}

// 音程の検出結果を、その音が出力に来る時刻まで取っておく(遅延が短いときはすぐ使う)
void Dsp::pushPending (int64_t at, bool voiced, double hz)
{
	Pending pd {};
	pd.at = at;
	pd.voiced = voiced;
	if (!voiced)
	{
		// 検出が短く途切れただけ(印は続いている)なら、音の中心は保つ
		if (marks_.marks ().empty () || marks_.marks ().back ().period <= 0.0)
			center_.reset ();
	}
	else
	{
		pd.inNote = 69.0 + 12.0 * std::log2 (hz / 440.0);
		const double center = center_.push (pd.inNote);
		for (int k = 0; k < kVoices; ++k)
		{
			const double st = harmonySemitones (center, p_.key, p_.scale, p_.voice[k].interval, voices_[k].anchor);
			pd.ratio[k] = std::exp2 (st / 12.0);
			pd.note[k] = pd.inNote + st;
		}
	}
	pending_.push_back (pd);
}

void Dsp::synthesize (Voice& v, int64_t upTo)
{
	const int64_t newest = now_ - 1;
	const double unv = kUnvoicedMs * 0.001 * sr_;
	const double ratio = v.ratio * std::exp2 (v.detune / 1200.0);
	const double formant = std::pow (ratio, std::clamp (p_.formant, 0.0, 1.0));
	for (;;)
	{
		const double ts = v.nextSynth;
		const Tune::Mark* best = nullptr;
		double bestDist = 1e30;
		for (const Tune::Mark& mk : marks_.marks ())
		{
			const double P = mk.period > 0.0 ? mk.period : unv;
			const double Ps = mk.period > 0.0 ? P / ratio : unv;
			const double lh = std::min (P, Ps) * std::max (1.0, formant);
			if (mk.fine + lh + 3.0 > static_cast<double> (newest))
				continue;
			const double d = std::fabs (mk.fine - ts);
			if (d < bestDist)
			{
				bestDist = d;
				best = &mk;
			}
		}
		const bool voiced = best && best->period > 0.0;
		const double Pa = voiced ? best->period : unv;
		const double Ps = voiced ? Pa / ratio : unv;
		const double lh = voiced ? std::min (Pa, Ps) : unv;
		if (ts - lh > static_cast<double> (upTo))
			return;
		if (voiced) // 無声の所には何も重ねない
		{
			double center = best->fine;
			center = std::min (center, static_cast<double> (newest) - lh * formant - 3.0);
			const int64_t t0 = static_cast<int64_t> (std::lround (ts));
			const double frac = ts - static_cast<double> (t0); // 印の端数。粒の位置を 1 サンプルより細かく合わせる
			const Tune::Neighbor nb = marks_.neighbor (*best, ts, lh * formant, static_cast<double> (newest), ratio); // 混ぜる隣の周期
			const auto read = [&] (double d) {
				const double y = monoAt (center + d);
				return nb.blend > 0.0 ? y + (monoAt (nb.fine + d) - y) * nb.blend : y;
			};
			const int n = v.grain.make (read, lh, frac, Pa, Ps, ratio, formant);
			for (int k = -n; k <= n; ++k)
				v.ola[static_cast<uint32_t> (t0 + k) & mask_] += static_cast<float> (v.grain.at (k, n));
		}
		v.nextSynth = ts + Ps;
	}
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m)
{
	const int nc = std::min (numChannels, maxCh_);
	const double inv = 1.0 / std::max (1, numChannels);
	const double cr = coefFor (kRatioSmoothMs, sr_), cg = coefFor (kGainSmoothMs, sr_);
	const double cd = 1.0 - std::exp (-1.0 / (kDetuneSmoothSec * sr_));
	const double maxP = kMaxPeriodMs * 0.001 * sr_;
	const double human = std::clamp (p_.humanize, 0.0, 1.0);
	const double dryT = p_.bypass ? 1.0 : (p_.dryDb <= kDryOffDb ? 0.0 : std::pow (10.0, p_.dryDb / 20.0));
	double gainT[kVoices], gl[kVoices], gr[kVoices], delaySamples[kVoices];
	bool active[kVoices];
	for (int k = 0; k < kVoices; ++k)
	{
		const VoiceParams& vp = p_.voice[k];
		active[k] = !p_.bypass && p_.keyValid && vp.interval != kIntervalOff;
		gainT[k] = active[k] ? std::pow (10.0, vp.levelDb / 20.0) : 0.0;
		const double a = (std::clamp (vp.pan, -1.0, 1.0) + 1.0) * kPi * 0.25;
		gl[k] = std::cos (a);
		gr[k] = std::sin (a);
		delaySamples[k] = human * kHumanDelayMs[k] * 0.001 * sr_;
	}
	const int64_t detunePeriod = static_cast<int64_t> (kDetuneSec * sr_);
	const int64_t trackCenter = static_cast<int64_t> (kTrackCenterMs * 0.001 * sr_);
	const double fadeStep = 1.0 / (kSwitchFadeMs * 0.001 * sr_);
	// キーが変わったら、前に選んだスケールの音は使わない(新しいキーで選び直す)
	const int keyStamp = p_.key + 12 * p_.scale;
	if (keyStamp != keyStamp_)
	{
		keyStamp_ = keyStamp;
		for (auto& v : voices_)
			v.anchor = -1.0;
	}

	for (int i = 0; i < numSamples; ++i)
	{
		// 遅延の切り替え: 5ms で消してから切り替え、5ms で戻す
		if (wantLatency_ != latency_)
		{
			fade_ -= fadeStep;
			if (fade_ <= 0.0)
			{
				fade_ = 0.0;
				switchLatency (wantLatency_);
			}
		}
		else if (fade_ < 1.0)
			fade_ = std::min (1.0, fade_ + fadeStep);
		double x = 0.0;
		for (int c = 0; c < numChannels; ++c)
			x += static_cast<double> (in[c][i]);
		x *= inv;
		const uint32_t w = static_cast<uint32_t> (now_) & mask_;
		for (int c = 0; c < nc; ++c)
			dry_[c][w] = static_cast<float> (in[c][i]);
		for (int c = nc; c < maxCh_; ++c)
			dry_[c][w] = static_cast<float> (x);
		mono_[w] = static_cast<float> (x);
		++now_;

		const bool detected = tracker_.push (static_cast<float> (x));
		if (detected)
		{
			// 検出結果は約 16ms 前の音を表す
			pushPending (now_ - trackCenter, tracker_.voiced (), tracker_.hz ());
			voiced_ = tracker_.voiced (); // 表示用は検出したそのとき
		}
		{
			const int64_t uNow = now_ - 1 - latency_;
			while (!pending_.empty () && pending_.front ().at <= uNow)
			{
				const Pending& pd = pending_.front ();
				appliedVoiced_ = pd.voiced;
				if (pd.voiced)
				{
					inNote_ = pd.inNote;
					for (int k = 0; k < kVoices; ++k)
					{
						voices_[k].ratioTarget = pd.ratio[k];
						voices_[k].note = active[k] ? pd.note[k] : 0.0;
					}
				}
				pending_.pop_front ();
			}
		}
		// 人間らしさ: 音程の揺れの目標を時々変える
		if (++detuneTimer_ >= detunePeriod)
		{
			detuneTimer_ = 0;
			for (auto& v : voices_)
			{
				v.rng = v.rng * 1664525u + 1013904223u;
				const double r = (static_cast<double> (v.rng >> 8) / 16777216.0) * 2.0 - 1.0;
				v.detuneTarget = r * kHumanCents * human;
			}
		}
		// 合成が済んだ所より前の印は付け直さない(どちらかの声が先に進んでいる方に合わせる)
		double from = static_cast<double> (now_ - 1 - latency_);
		for (int k = 0; k < kVoices; ++k)
			if (active[k])
				from = std::max (from, voices_[k].nextSynth);
		// 検出より先に短い窓で周期が見つかったら、その音程でハモりの度数も決めておく
		const double quick = marks_.push (x, tracker_, detected, from, latency_);
		if (quick > 0.0)
			pushPending (now_ - trackCenter / 2, true, sr_ / quick);

		const int64_t u = now_ - 1 - latency_;
		for (int k = 0; k < kVoices; ++k)
		{
			Voice& v = voices_[k];
			// 倍率は対数でなめらかに
			v.ratio = std::exp2 (std::log2 (v.ratio) + (std::log2 (v.ratioTarget) - std::log2 (v.ratio)) * cr);
			v.detune += (v.detuneTarget - v.detune) * cd;
			if (active[k] || v.gain > 1e-4)
				synthesize (v, u);
			else
				v.nextSynth = static_cast<double> (u);
		}
		marks_.dropBefore (static_cast<double> (u) - 3.0 * maxP);

		dryGain_ += (dryT - dryGain_) * cg;
		const uint32_t r = static_cast<uint32_t> (u) & mask_;
		double hl = 0.0, hr = 0.0;
		for (int k = 0; k < kVoices; ++k)
		{
			Voice& v = voices_[k];
			v.gain += (gainT[k] - v.gain) * cg;
			const float h = v.ola[r];
			v.ola[r] = 0.0f;
			// 人間らしさの遅れ
			v.delay[v.delayPos] = h;
			const double rp = static_cast<double> (v.delayPos) - delaySamples[k];
			const double fl = std::floor (rp);
			const double t = rp - fl;
			const uint32_t i0 = static_cast<uint32_t> (static_cast<int64_t> (fl)) & delayMask_;
			const double y = v.delay[i0] + (v.delay[(i0 + 1) & delayMask_] - v.delay[i0]) * t;
			v.delayPos = (v.delayPos + 1) & delayMask_;
			hl += y * v.gain * gl[k];
			hr += y * v.gain * gr[k];
		}
		if (numChannels >= 2)
		{
			out[0][i] = static_cast<T> ((dry_[0][r] * dryGain_ + hl) * fade_);
			out[1][i] = static_cast<T> ((dry_[std::min (1, maxCh_ - 1)][r] * dryGain_ + hr) * fade_);
			for (int c = 2; c < numChannels; ++c)
				out[c][i] = out[0][i];
		}
		else if (numChannels == 1)
			out[0][i] = static_cast<T> ((dry_[0][r] * dryGain_ + 0.7071 * (hl + hr)) * fade_);
	}
	m.inNote = appliedVoiced_ ? static_cast<float> (inNote_) : 0.0f;
	for (int k = 0; k < kVoices; ++k)
		m.voiceNote[k] = appliedVoiced_ && active[k] ? static_cast<float> (voices_[k].note) : 0.0f;
}

template void Dsp::process<Steinberg::Vst::Sample32> (Steinberg::Vst::Sample32* const*, Steinberg::Vst::Sample32* const*,
                                                       int, int, Meter&);
template void Dsp::process<Steinberg::Vst::Sample64> (Steinberg::Vst::Sample64* const*, Steinberg::Vst::Sample64* const*,
                                                       int, int, Meter&);

} // namespace Harmony
