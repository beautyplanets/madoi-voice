// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "monitor.h"

#include "lang.h"

#include <algorithm>
#include <cmath>
#include <cwchar>

namespace PitchMonitor {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kPeakLoHz = 40.0, kPeakHiHz = 8000.0;
constexpr float kPeakFloorDb = -90.0f;
constexpr float kPeakRangeDb = 60.0f;   // いちばん強い山からこれ以上小さい山は出さない
constexpr double kPeakMergeCents = 30.0;
constexpr float kFallDbPerSec = 40.0f;
constexpr float kFloorDb = -140.0f;
constexpr float kOctaveFixDb = 25.0f;

const wchar_t* const kEn[12] = {L"C", L"C#", L"D", L"D#", L"E", L"F", L"F#", L"G", L"G#", L"A", L"A#", L"B"};
const wchar_t* const kJa[12] = {L"ド", L"ド#", L"レ", L"レ#", L"ミ", L"ファ", L"ファ#", L"ソ", L"ソ#", L"ラ", L"ラ#", L"シ"};
// 英語の画面では、ドレミ表記を Do Re Mi で出す
const wchar_t* const kSolfa[12] = {L"Do", L"Do#", L"Re", L"Re#", L"Mi", L"Fa", L"Fa#", L"Sol", L"Sol#", L"La", L"La#", L"Si"};
} // namespace

NoteInfo noteOf (double hz, double refA4)
{
	NoteInfo n;
	if (hz <= 0.0 || refA4 <= 0.0)
		return n;
	n.midi = 69.0 + 12.0 * std::log2 (hz / refA4);
	n.nearest = static_cast<int> (std::floor (n.midi + 0.5));
	n.cents = (n.midi - n.nearest) * 100.0;
	return n;
}

const wchar_t* pitchClassName (int midi, bool doremi)
{
	const int pc = ((midi % 12) + 12) % 12;
	return doremi ? (Madoi::uiJapanese () ? kJa[pc] : kSolfa[pc]) : kEn[pc];
}

void noteName (wchar_t* buf, size_t size, int midi, bool doremi)
{
	const int octave = static_cast<int> (std::floor (midi / 12.0)) - 1; // MIDI 60 = C4
	std::swprintf (buf, size, L"%ls%d", pitchClassName (midi, doremi), octave);
}

void Analyzer::prepare (double sampleRate)
{
	sr_ = sampleRate > 0 ? sampleRate : 48000.0;
	n_ = 1024;
	while (n_ < static_cast<int> (0.16 * sr_))
		n_ <<= 1;
	fft_.init (n_);
	ring_.assign (n_, 0.0f);
	window_.resize (n_);
	double sum = 0.0;
	for (int i = 0; i < n_; ++i)
	{
		window_[i] = static_cast<float> (0.5 - 0.5 * std::cos (2.0 * kPi * (i + 0.5) / n_));
		sum += window_[i];
	}
	norm_ = static_cast<float> (2.0 / sum); // 正弦波の振幅になるように
	re_.assign (n_, 0.0f);
	im_.assign (n_, 0.0f);
	raw_.assign (n_ / 2 + 1, kFloorDb);
	display_.assign (n_ / 2 + 1, kFloorDb);
	tracker_.prepare (sr_);
	reset ();
}

void Analyzer::reset ()
{
	tracker_.reset ();
	std::fill (ring_.begin (), ring_.end (), 0.0f);
	ringPos_ = 0;
	std::fill (display_.begin (), display_.end (), kFloorDb);
	peaks_.clear ();
	head_ = count_ = sinceSpectrum_ = 0;
	voiced_ = false;
	hz_ = lastHz_ = 0.0;
	levelDb_ = -200.0;
}

void Analyzer::feed (const float* x, int n, double endTime)
{
	for (int i = 0; i < n; ++i)
	{
		ring_[ringPos_] = x[i];
		ringPos_ = (ringPos_ + 1) % n_;
		if (tracker_.push (x[i]))
		{
			voiced_ = tracker_.voiced ();
			hz_ = voiced_ ? tracker_.hz () : 0.0;
			levelDb_ = tracker_.levelDb ();
			if (voiced_)
				lastHz_ = hz_;
			Point& p = hist_[head_];
			p.t = endTime - static_cast<double> (n - 1 - i) / sr_;
			p.hz = static_cast<float> (hz_);
			p.levelDb = static_cast<float> (levelDb_);
			head_ = (head_ + 1) % kHistory;
			count_ = std::min (count_ + 1, kHistory);
			++sinceSpectrum_;
		}
	}
}

void Analyzer::updateSpectrum (double dt, int maxPeaks)
{
	for (int i = 0; i < n_; ++i)
	{
		re_[i] = ring_[(ringPos_ + i) % n_] * window_[i];
		im_[i] = 0.0f;
	}
	fft_.forward (re_.data (), im_.data ());
	const int bins = n_ / 2 + 1;
	const float fall = static_cast<float> (kFallDbPerSec * std::max (0.0, dt));
	for (int b = 0; b < bins; ++b)
	{
		const double m = std::sqrt (static_cast<double> (re_[b]) * re_[b] + static_cast<double> (im_[b]) * im_[b]) * norm_;
		const float db = m > 1e-12 ? static_cast<float> (20.0 * std::log10 (m)) : kFloorDb;
		raw_[b] = std::max (db, kFloorDb);
		display_[b] = std::max (raw_[b], display_[b] - fall);
	}

	// オクターブ下の読み違えの手直し: 測った音程の所にほとんど音が無く、2 倍の所に強い山があれば 2 倍にする
	// (音程の検出は 1 オクターブ下を選びやすいので、高い声のときに起きる)
	if (voiced_ && hz_ > 0.0)
	{
		auto around = [&] (double f) {
			const int c = static_cast<int> (f / (sr_ / n_) + 0.5);
			float m = kFloorDb;
			for (int b = std::max (0, c - 2); b <= std::min (bins - 1, c + 2); ++b)
				m = std::max (m, raw_[b]);
			return m;
		};
		// 3 倍の所(本当の音程の 1.5 倍)にも音が無いことを確かめる。基音だけ弱い声(低域を削った声など)を誤って直さないため
		const float twice = around (hz_ * 2.0);
		if (around (hz_) < twice - kOctaveFixDb && around (hz_ * 3.0) < twice - kOctaveFixDb)
		{
			hz_ *= 2.0;
			lastHz_ = hz_;
			for (int i = 0; i < sinceSpectrum_ && i < count_; ++i)
			{
				Point& p = hist_[(head_ - 1 - i + kHistory) % kHistory];
				if (p.hz > 0.0f)
					p.hz *= 2.0f;
			}
		}
	}
	sinceSpectrum_ = 0;

	// ピーク(今の値で探す。表示用の下がり方は使わない)
	peaks_.clear ();
	if (maxPeaks <= 0)
		return;
	const double binHz = sr_ / n_;
	const int lo = std::max (4, static_cast<int> (kPeakLoHz / binHz));
	const int hi = std::min (bins - 5, static_cast<int> (std::min (kPeakHiHz, sr_ * 0.45) / binHz));
	float top = kFloorDb;
	for (int b = lo; b <= hi; ++b)
		top = std::max (top, raw_[b]);
	const float floor = std::max (kPeakFloorDb, top - kPeakRangeDb);
	std::vector<Peak> cand;
	for (int b = lo; b <= hi; ++b)
	{
		const float v = raw_[b];
		if (v < floor || v <= raw_[b - 1] || v < raw_[b + 1])
			continue;
		bool isMax = true;
		for (int k = -3; k <= 3 && isMax; ++k)
			if (k != 0 && raw_[b + k] > v)
				isMax = false;
		if (!isMax)
			continue;
		const double a = raw_[b - 1], c = raw_[b + 1];
		const double den = a - 2.0 * v + c;
		const double p = den < 0.0 ? std::clamp (0.5 * (a - c) / den, -0.5, 0.5) : 0.0;
		Peak pk;
		pk.hz = (b + p) * binHz;
		pk.db = static_cast<float> (v - 0.25 * (a - c) * p);
		cand.push_back (pk);
	}
	std::sort (cand.begin (), cand.end (), [] (const Peak& x, const Peak& y) { return x.db > y.db; });
	for (const Peak& c : cand)
	{
		bool close = false;
		for (const Peak& k : peaks_)
			if (std::fabs (1200.0 * std::log2 (c.hz / k.hz)) < kPeakMergeCents)
				close = true;
		if (close)
			continue;
		peaks_.push_back (c);
		if (static_cast<int> (peaks_.size ()) >= maxPeaks)
			break;
	}
}

} // namespace PitchMonitor
