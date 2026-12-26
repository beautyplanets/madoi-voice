// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "keydetect.h"

#include <algorithm>
#include <cmath>

namespace AutoAdapt {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kMinHz = 55.0, kMaxHz = 2000.0;
constexpr double kBassMinHz = 50.0, kBassMaxHz = 260.0;
constexpr double kTuneMinHz = 150.0;
constexpr double kGateDb = -55.0;
// キーの型(主音 = 0)。[メジャー / マイナー][全体 / 低音]。
// キーの分かるポップスの MIDI(POP909)を合成した伴奏で、正しいキーの確率が高くなるように求めた(README)
constexpr double kProfile[2][2][12] = {
    {{10.52, -4.48, 3.85, -5.73, 7.71, -0.16, -4.29, 8.53, -4.55, -0.91, -9.75, 0.61},
     {1.66, -3.28, 0.10, -3.63, 2.09, 2.79, -5.26, 3.19, 1.25, 2.72, -4.95, 1.97}},
    {{6.46, -10.32, 5.34, 9.20, -6.47, -0.18, -2.13, 8.26, -2.77, -7.78, 0.11, -1.07},
     {5.28, -5.02, 0.36, 1.04, -3.01, 1.41, -3.69, 3.26, 2.79, -5.06, 3.13, 0.83}},
};
// 値を確率に直すときの鋭さ。聴いた長さ(秒)の平方根に比例させる(学習に使っていない曲で確信度と正解率が合うように決めた)
constexpr double kSharpness = 0.47, kSharpnessMaxSec = 30.0;
} // namespace

void KeyDetector::prepare (double sampleRate)
{
	sr_ = sampleRate > 0 ? sampleRate : 48000.0;
	size_ = 8192;
	while (size_ < 65536 && sr_ / size_ > 8.0) // 88.2kHz 以上でも周波数の細かさを保つ
		size_ *= 2;
	fft_.init (size_);
	buf_.assign (size_, 0.0f);
	win_.resize (size_);
	re_.resize (size_);
	im_.resize (size_);
	for (int i = 0; i < size_; ++i)
		win_[i] = static_cast<float> (0.5 - 0.5 * std::cos (2.0 * kPi * i / size_));
	reset ();
}

void KeyDetector::reset ()
{
	std::fill (buf_.begin (), buf_.end (), 0.0f);
	pos_ = fill_ = 0;
	tuneRe_ = tuneIm_ = 0.0;
	std::fill (chroma_, chroma_ + 12, 0.0);
	std::fill (bass_, bass_ + 12, 0.0);
	std::fill (bassSec_, bassSec_ + 12, 0.0);
	activeSec_ = 0.0;
}

void KeyDetector::push (float x)
{
	buf_[pos_] = x;
	pos_ = (pos_ + 1) % size_;
	if (++fill_ >= size_ / 2) // 半分ずつ重ねる
	{
		fill_ = 0;
		analyzeFrame ();
	}
}

void KeyDetector::analyzeFrame ()
{
	double e = 0.0;
	for (int i = 0; i < size_; ++i)
	{
		const float v = buf_[(pos_ + i) % size_];
		e += static_cast<double> (v) * v;
		re_[i] = v * win_[i];
		im_[i] = 0.0f;
	}
	const double rmsDb = 10.0 * std::log10 (e / size_ + 1e-20);
	if (rmsDb < kGateDb)
		return;
	fft_.forward (re_.data (), im_.data ());
	// 振幅
	std::vector<float>& mag = re_; // 使い回す(前半だけ使う)
	for (int k = 0; k < size_ / 2; ++k)
		mag[k] = std::sqrt (re_[k] * re_[k] + im_[k] * im_[k]);
	// 山だけ(両隣 2 ビンより大きい)。頂点の周波数は、対数の振幅に放物線を当てて求める
	const double binHz = sr_ / size_;
	auto isPeak = [mag = mag.data ()] (int k) {
		const float m = mag[k];
		return m > mag[k - 1] && m > mag[k + 1] && m > mag[k - 2] && m > mag[k + 2];
	};
	auto peakMidi = [mag = mag.data (), binHz] (int k) {
		const double a = std::log (mag[k - 1] + 1e-9), b = std::log (mag[k] + 1e-9), c = std::log (mag[k + 1] + 1e-9);
		const double den = a - 2.0 * b + c;
		const double d = den < -1e-9 ? std::clamp (0.5 * (a - c) / den, -0.5, 0.5) : 0.0;
		return 69.0 + 12.0 * std::log2 ((k + d) * binHz / 440.0);
	};
	const int first = std::max (2, static_cast<int> (kBassMinHz / binHz));
	const int last = std::min (size_ / 2 - 3, static_cast<int> (kMaxHz / binHz) + 1);
	const double tuneMinMidi = 69.0 + 12.0 * std::log2 (kTuneMinHz / 440.0);
	for (int k = first; k <= last; ++k)
	{
		if (!isPeak (k))
			continue;
		const double midi = peakMidi (k);
		if (midi < tuneMinMidi)
			continue;
		const double v = std::sqrt (static_cast<double> (mag[k]));
		tuneRe_ += v * std::cos (2.0 * kPi * midi);
		tuneIm_ += v * std::sin (2.0 * kPi * midi);
	}
	const double tune = std::atan2 (tuneIm_, tuneRe_) / (2.0 * kPi); // 半音単位
	double c[12] = {}, bass[12] = {};
	double total = 0.0, bassTotal = 0.0;
	for (int k = first; k <= last; ++k)
	{
		if (!isPeak (k))
			continue;
		const double midi = peakMidi (k);
		const double f = 440.0 * std::exp2 ((midi - 69.0) / 12.0);
		const int pc = ((static_cast<int> (std::lround (midi - tune)) % 12) + 12) % 12;
		if (f > kMinHz && f < kMaxHz)
		{
			const double v = std::sqrt (static_cast<double> (mag[k]));
			c[pc] += v;
			total += v;
		}
		if (f > kBassMinHz && f < kBassMaxHz)
		{
			bass[pc] += mag[k];
			bassTotal += mag[k];
		}
	}
	if (total <= 0.0)
		return;
	for (int i = 0; i < 12; ++i)
	{
		chroma_[i] += c[i] / total;
		if (bassTotal > 0.0)
			bass_[i] += bass[i] / bassTotal;
	}
	activeSec_ += (size_ / 2) / sr_;
	const int bp = static_cast<int> (std::max_element (bass, bass + 12) - bass);
	if (bass[bp] > 0.0)
		bassSec_[bp] += (size_ / 2) / sr_;
}

KeyDetector::Result KeyDetector::result () const
{
	Result r;
	double sum = 0.0, bassSum = 0.0;
	for (int i = 0; i < 12; ++i)
	{
		sum += chroma_[i];
		bassSum += bass_[i];
	}
	if (sum <= 0.0)
		return r;
	double a[12], b[12];
	for (int i = 0; i < 12; ++i)
	{
		a[i] = std::sqrt (chroma_[i] / sum);
		b[i] = bassSum > 0.0 ? std::sqrt (bass_[i] / bassSum) : 0.0;
	}
	double score[2][12];
	for (int mode = 0; mode < 2; ++mode)
		for (int t = 0; t < 12; ++t)
		{
			double v = 0.0;
			for (int i = 0; i < 12; ++i)
				v += kProfile[mode][0][i] * a[(i + t) % 12] + kProfile[mode][1][i] * b[(i + t) % 12];
			score[mode][t] = v;
			if (v > score[r.mode][r.tonic])
			{
				r.tonic = t;
				r.mode = mode;
			}
		}
	r.valid = true;
	// 平行調は使う音が同じなので、受け手(Tune・Harmony)の結果は変わらない。そこで迷っても確信度は下げない
	const double sharp = kSharpness * std::sqrt (std::min (activeSec_, kSharpnessMaxSec));
	double all = 0.0, same = 0.0;
	for (int mode = 0; mode < 2; ++mode)
		for (int t = 0; t < 12; ++t)
		{
			const double e = std::exp (sharp * (score[mode][t] - score[r.mode][r.tonic]));
			all += e;
			if (sameScale (t, mode, r.tonic, r.mode))
				same += e;
		}
	for (double sec : bassSec_)
		if (sec >= 0.4)
			++r.roots;
	const double variety = std::clamp ((r.roots - 1) / 2.0, 0.0, 1.0);
	r.confidence = same / all * variety;
	return r;
}

} // namespace AutoAdapt
