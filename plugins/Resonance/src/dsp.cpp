// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include <algorithm>
#include <cmath>

namespace Resonance {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr int kStep = 16;               // 判定と係数の更新の間隔(サンプル)
constexpr double kVoicedDb = 12.0;      // 150Hz〜1.5kHz が 5kHz 以上よりこれだけ大きければ全部効く
constexpr double kSilenceLoDb = -65.0;  // 無音の判定
constexpr double kSilenceHiDb = -55.0;
constexpr double kTiny = 1e-20;

double coef (double sec, double sr) { return 1.0 - std::exp (-1.0 / (sec * sr)); }
double toDb (double p) { return 10.0 * std::log10 (p + kTiny); }
// ふだんの大きさをどれだけ超えたら効かせるか(dB)。50% で 12dB。2kHz より下は耳に痛くなりにくいので、1 オクターブで 3dB 上げる
double threshDb (double sens, double hz) { return 16.0 - 0.08 * sens + 3.0 * std::max (0.0, std::log2 (2000.0 / hz)); }
constexpr double kStickDb = 4.0;       // 突き出しがこれだけあれば全部効く
constexpr double kCommon = 0.5;        // 全バンドのずれの平均を、突き出しからどれだけ引くか
constexpr double kLearnSec = 30.0;     // ふだんの声を平均する長さ
constexpr double kLearnStartSec = 0.5; // 声が来てから、この長さをかけて効かせ始める
constexpr double kShapePriorSec = 4.0; // 始めの形を、何秒ぶん覚えたものとして扱うか
constexpr double kLearnMaxDb = 20.0;   // 1 回に覚えるずれの上限(音の無い帯域を極端に小さく覚えない)
// 始めの声の形(150Hz〜1.5kHz に対する dB)。手元の録音のおおよその平均
double priorShapeDb (double hz) { return -23.0 - 8.0 * std::max (0.0, std::log2 (hz / 4500.0)); }
} // namespace

Dsp::Biquad Dsp::bandpass (double fc, double q, double sr)
{
	const double w = 2.0 * kPi * fc / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
	Biquad b;
	b.b0 = al / a0;
	b.b1 = 0.0;
	b.b2 = -al / a0;
	b.a1 = -2.0 * c / a0;
	b.a2 = (1.0 - al) / a0;
	return b;
}

Dsp::Biquad Dsp::lowpass (double fc, double q, double sr)
{
	const double w = 2.0 * kPi * fc / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
	Biquad b;
	b.b0 = (1.0 - c) / 2.0 / a0;
	b.b1 = (1.0 - c) / a0;
	b.b2 = b.b0;
	b.a1 = -2.0 * c / a0;
	b.a2 = (1.0 - al) / a0;
	return b;
}

Dsp::Biquad Dsp::highpass (double fc, double q, double sr)
{
	const double w = 2.0 * kPi * fc / sr, c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
	Biquad b;
	b.b0 = (1.0 + c) / 2.0 / a0;
	b.b1 = -(1.0 + c) / a0;
	b.b2 = b.b0;
	b.a1 = -2.0 * c / a0;
	b.a2 = (1.0 - al) / a0;
	return b;
}

void Dsp::prepare (double sampleRate)
{
	sr_ = sampleRate;
	aAtt_ = coef (0.010, sr_);
	aRel_ = coef (0.080, sr_);
	aGate_ = coef (0.010, sr_);
	aCutAtt_ = coef (0.010, sr_ / kStep);
	aCutRel_ = coef (0.120, sr_ / kStep);
	lmHp_ = highpass (150.0, 0.7071, sr_);
	lmLp_ = lowpass (1500.0, 0.7071, sr_);
	hfHp_ = highpass (std::min (5000.0, sr_ * 0.4), 0.7071, sr_);
	size_t size = 1;
	while (size < static_cast<size_t> (sr_ * (kSpecLookahead.max + 15.0) * 0.001))
		size <<= 1;
	for (auto& l : line_)
		l.assign (size, 0.0f);
	lineMask_ = static_cast<long long> (size - 1);
	xfadeLen_ = std::max (1, static_cast<int> (std::lround (0.010 * sr_)));
	delay_ = oldDelay_ = std::max (0, static_cast<int> (std::lround (p_.lookaheadMs * 0.001 * sr_)));
	lo_ = hi_ = 0.0;
	layoutBands ();
	reset ();
}

void Dsp::reset ()
{
	for (int j = 0; j < kBands + 2; ++j)
	{
		det1_[j].clear ();
		det2_[j].clear ();
		env_[j] = 0.0;
		shape_[j] = priorShapeDb (center_[j]);
	}
	lmHp_.clear ();
	lmLp_.clear ();
	hfHp_.clear ();
	lm_ = hf_ = lmEnv_ = 0.0;
	loudAvg_ = learned_ = 0.0;
	decimate_ = 0;
	hold_ = 1.0;
	for (int b = 0; b < kBands; ++b)
	{
		cut_[b] = target_[b] = stick_[b] = 0.0;
		applied_[b] = -1.0;
		for (int c = 0; c < kMaxChannels; ++c)
			ic1_[b][c] = ic2_[b][c] = 0.0;
		updateBell (b);
	}
	for (auto& l : line_)
		std::fill (l.begin (), l.end (), 0.0f);
	pos_ = 0;
	xfade_ = 0;
	oldDelay_ = delay_;
}

void Dsp::setParams (const Params& p)
{
	p_ = p;
	layoutBands ();
	const int d = std::max (0, static_cast<int> (std::lround (p_.lookaheadMs * 0.001 * sr_)));
	if (d != delay_ && !line_[0].empty ())
	{
		// 古い遅延から新しい遅延へ 10ms かけて入れ替える(入れ替え中にまた変わったら、今の位置から始め直す)
		oldDelay_ = delay_;
		delay_ = d;
		xfade_ = xfadeLen_;
	}
}

// 帯域が変わったらバンドの中心と検出のフィルタを作り直す
void Dsp::layoutBands ()
{
	double lo, hi;
	effectiveRange (p_.rangeLow, p_.rangeHigh, lo, hi);
	hi = std::min (hi, sr_ * 0.45);
	lo = std::min (lo, hi / kMinRangeRatio);
	if (std::fabs (lo - lo_) < 0.5 && std::fabs (hi - hi_) < 0.5)
		return;
	lo_ = lo;
	hi_ = hi;
	const double r = std::pow (hi / lo, 1.0 / kBands); // 1 バンドの幅(比)
	q_ = std::sqrt (r) / (r - 1.0);
	for (int j = 0; j < kBands + 2; ++j)
	{
		center_[j] = std::clamp (lo * std::pow (r, j - 0.5), 60.0, sr_ * 0.47);
		det1_[j] = bandpass (center_[j], q_, sr_);
		det2_[j] = bandpass (center_[j], q_, sr_);
		env_[j] = 0.0;
		shape_[j] = priorShapeDb (center_[j]); // バンドの場所が変わるので覚え直す
	}
	learned_ = std::min (learned_, kLearnStartSec);
	for (int b = 0; b < kBands; ++b)
	{
		applied_[b] = -1.0; // 係数を計算し直す
		updateBell (b);
	}
}

// ベル型のカット(状態変数フィルタ。A = 10^(dB/40)、中心の利得が dB)
void Dsp::updateBell (int b)
{
	// 0 に戻ったときは必ず反映する(わずかな効きを残さない)
	if (cut_[b] == applied_[b] || (cut_[b] != 0.0 && std::fabs (cut_[b] - applied_[b]) < 0.005))
		return;
	applied_[b] = cut_[b];
	const double A = std::pow (10.0, -cut_[b] / 40.0);
	g_[b] = std::tan (kPi * center_[b + 1] / sr_);
	k_[b] = 1.0 / (q_ * A);
	a1_[b] = 1.0 / (1.0 + g_[b] * (g_[b] + k_[b]));
	a2_[b] = g_[b] * a1_[b];
	a3_[b] = g_[b] * a2_[b];
	m1_[b] = k_[b] * (A * A - 1.0);
}

void Dsp::decide ()
{
	// 無声音・無音で止める
	const double lmDb = toDb (lm_), hfDb = toDb (hf_);
	const double voiced = std::clamp ((lmDb - hfDb) / kVoicedDb, 0.0, 1.0);
	const double loud = std::clamp ((lmDb - kSilenceLoDb) / (kSilenceHiDb - kSilenceLoDb), 0.0, 1.0);
	const double on = voiced * loud;
	hold_ = 1.0 - on;

	const double maxCut = kMaxCutDb * std::clamp (p_.amount, 0.0, 100.0) / 100.0;
	// ふだんの声とのずれ
	const double low = toDb (lmEnv_);
	double dev[kBands + 2], mean = 0.0;
	for (int j = 0; j < kBands + 2; ++j)
	{
		dev[j] = toDb (env_[j]) - low - shape_[j];
		mean += dev[j] / (kBands + 2);
	}
	const double louder = learned_ > 0.0 ? low - loudAvg_ : 0.0;
	const double ready = std::min (learned_ / kLearnStartSec, 1.0);
	// 声の区間でふだんの形と大きさを覚える(始めは覚えた時間ぶんの平均、その後は 30 秒で追う)
	if (on > 0.5)
	{
		const double dt = kStep / sr_;
		if (learned_ <= 0.0)
			loudAvg_ = low;
		learned_ = std::min (learned_ + dt, kLearnSec);
		loudAvg_ += (low - loudAvg_) * dt / learned_;
		const double shapeSec = std::min (learned_ + kShapePriorSec, kLearnSec);
		for (int j = 0; j < kBands + 2; ++j)
			shape_[j] += std::clamp (dev[j], -kLearnMaxDb, kLearnMaxDb) * dt / shapeSec;
	}
	for (int b = 0; b < kBands; ++b)
	{
		const int j = b + 1;
		stick_[b] = dev[j] - kCommon * mean;
		const double over = dev[j] + louder - threshDb (p_.sens, center_[j]);
		target_[b] = on * ready * std::clamp (stick_[b] / kStickDb, 0.0, 1.0) * std::clamp (over, 0.0, maxCut);
		const double t = target_[b];
		cut_[b] += (t - cut_[b]) * (t > cut_[b] ? aCutAtt_ : aCutRel_);
		if (cut_[b] < 0.001 && t == 0.0)
			cut_[b] = 0.0;
		updateBell (b);
	}
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m)
{
	if (line_[0].empty ())
		prepare (sr_); // setupProcessing の前に呼ばれたとき
	const int nc = std::min (numChannels, kMaxChannels);
	for (int i = 0; i < numSamples; ++i)
	{
		double x = 0.0;
		for (int c = 0; c < nc; ++c)
		{
			const float v = static_cast<float> (in[c][i]);
			line_[c][static_cast<size_t> (pos_ & lineMask_)] = v;
			x += v;
		}
		x /= nc > 0 ? nc : 1;

		// 検出
		for (int j = 0; j < kBands + 2; ++j)
		{
			const double v = det2_[j].run (det1_[j].run (x));
			const double p = v * v;
			env_[j] += (p - env_[j]) * (p > env_[j] ? aAtt_ : aRel_);
		}
		const double lmv = lmLp_.run (lmHp_.run (x)), hfv = hfHp_.run (x);
		const double lmp = lmv * lmv;
		lm_ += (lmp - lm_) * aGate_;
		lmEnv_ += (lmp - lmEnv_) * (lmp > lmEnv_ ? aAtt_ : aRel_);
		hf_ += (hfv * hfv - hf_) * aGate_;
		if (++decimate_ >= kStep)
		{
			decimate_ = 0;
			if (p_.bypass)
			{
				for (int b = 0; b < kBands; ++b)
				{
					target_[b] = 0.0;
					cut_[b] += (0.0 - cut_[b]) * aCutRel_;
					if (cut_[b] < 0.001)
						cut_[b] = 0.0;
					updateBell (b);
				}
			}
			else
				decide ();
			for (int b = 0; b < kBands; ++b)
				m.cutDb[b] = std::max (m.cutDb[b], static_cast<float> (cut_[b]));
			m.hold = std::max (m.hold, static_cast<float> (hold_));
			m.levelDb = std::max (m.levelDb, static_cast<float> (toDb (lm_)));
		}

		// 遅らせた音(遅延を変えた直後は古い位置となめらかに入れ替える)
		double w = 1.0;
		if (xfade_ > 0)
		{
			w = 0.5 - 0.5 * std::cos (kPi * (1.0 - static_cast<double> (xfade_) / xfadeLen_));
			--xfade_;
		}
		for (int c = 0; c < nc; ++c)
		{
			const std::vector<float>& line = line_[c];
			double xd = line[static_cast<size_t> ((pos_ - delay_) & lineMask_)];
			if (w < 1.0)
				xd = w * xd + (1.0 - w) * line[static_cast<size_t> ((pos_ - oldDelay_) & lineMask_)];
			double y = xd;
			for (int b = 0; b < kBands; ++b)
			{
				if (cut_[b] <= 0.0 && ic1_[b][c] == 0.0 && ic2_[b][c] == 0.0)
					continue; // 何もしていないバンドは飛ばす(状態が 0 のときだけ)
				const double v3 = y - ic2_[b][c];
				const double v1 = a1_[b] * ic1_[b][c] + a2_[b] * v3;
				const double v2 = ic2_[b][c] + a2_[b] * ic1_[b][c] + a3_[b] * v3;
				ic1_[b][c] = 2.0 * v1 - ic1_[b][c];
				ic2_[b][c] = 2.0 * v2 - ic2_[b][c];
				y += m1_[b] * v1;
			}
			out[c][i] = static_cast<T> ((p_.listen && !p_.bypass) ? xd - y : y);
		}
		++pos_;
	}
}

template void Dsp::process<float> (float* const*, float* const*, int, int, Meter&);
template void Dsp::process<double> (double* const*, double* const*, int, int, Meter&);

} // namespace Resonance
