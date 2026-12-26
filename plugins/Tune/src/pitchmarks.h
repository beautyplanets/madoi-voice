// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: 声の 1 周期ごとに分析の印を付ける(TD-PSOLA 用)。MadoiShift と MadoiHarmony で共通
// 参照元: E. Moulines, F. Charpentier, "Pitch-synchronous waveform processing techniques for text-to-speech synthesis using diphones", Speech Communication 9(5-6), 453-467, 1990。検出の途切れと声の出だしの扱いは独自実装
#pragma once

#include "pitchtrack.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <vector>

namespace Tune {

constexpr double kMarkMaxPeriodMs = 1000.0 / 70.0; // 検出範囲の下限 70Hz
constexpr double kMarkUnvoicedMs = 5.0;            // 無声の間の印の間隔
constexpr double kMarkLpHz = 800.0;                // 印を探す波形の低域通過
constexpr double kHoldMs = 200.0;   // 検出が途切れても印を続ける最大
constexpr double kHoldCorr = 0.6;   // そのときに必要な、前の周期との似ている度合い(正規化相互相関)
constexpr double kQuickMs = 2.5;     // 短い窓で周期を探す間隔
constexpr double kQuickWinMs = 6.0;  // その窓の最短
constexpr double kQuickCorr = 0.80;  // 周期があるとみなす似ている度合い
constexpr double kQuickLow = 0.2;    // 低域の強さの割合がこれより小さければ子音・息とみなす
constexpr double kHoldLow = 0.1;     // 低域の強さの割合がこれより小さければ続けない(サ行にハモりを付けない)
constexpr double kTrackCorr = 0.5;   // 検出が有声のとき: 似ている度合いがこれ以上なら、似ている所に印を置く
constexpr double kTrackLatency = 1.8; //   遅延が周期のこの倍より長いときだけ使う
constexpr double kTrackRange = 0.2;  //   探す幅(周期に対する割合)
constexpr double kTrackPull = 0.05;  //   声の脈(低域の山)へ少しずつ寄せる割合。印が脈からずれていくのを防ぐ
constexpr double kBlendPeriod = 0.85; // 隣の周期と混ぜるのは、長さの比がこれより近いときだけ
constexpr double kHoldRange = 0.22; // 1 周期後の印を探す幅(周期に対する割合)

// 粒(窓を掛けて重ねる 1 つ分)を整える。
//  - 直流を抜く: 音程を上げると粒が 1 周期より短くなり、低い成分の山だけを切り取るので、粒ごとに直流が残る。
//    そのまま重ねると、声の高さより下に「ぼこぼこ」した成分が出る(「ん」のように低い成分ばかりの音で目立つ)
//  - 大きさをそろえる: 低い成分ばかりの音では、短い粒に入る量が減って、そこだけ小さく切れたように聞こえる。
//    元の 1 周期の強さに合わせる(-6〜+9.5dB)
class Grain
{
public:
	void prepare (double sampleRate) { buf_.assign (static_cast<size_t> (2.0 * kMarkMaxPeriodMs * 1.5 * 0.001 * sampleRate) + 16, 0.0); }
	void reset () { gain_ = 1.0; }

	// 窓の半分の長さ lh、印の端数 frac、元の周期 period、出力側の間隔 spacing、音程の倍率 ratio、粒を読む速さ f。
	// read(ずれ) = 分析の印から「ずれ」サンプル離れた所の入力。戻り値: 粒の範囲 -n..n の n
	template <typename Read>
	int make (Read read, double lh, double frac, double period, double spacing, double ratio, double f)
	{
		const int n = std::min (static_cast<int> (lh), static_cast<int> (buf_.size () / 2) - 1);
		double sw = 0.0, sx = 0.0;
		for (int k = -n; k <= n; ++k)
		{
			const double w = window (k, lh, frac);
			buf_[k + n] = read ((k - frac) * f);
			sw += w;
			sx += w * buf_[k + n];
		}
		// 動かす量が 1 半音より小さいときは、少しずつ弱める(0 なら元の音のまま)
		const double amount = std::min (1.0, std::fabs (std::log2 (ratio)) * 12.0);
		const double dc = sw > 0.0 ? amount * sx / sw : 0.0;
		double eg = 0.0;
		for (int k = -n; k <= n; ++k)
		{
			buf_[k + n] = (buf_[k + n] - dc) * window (k, lh, frac);
			eg += buf_[k + n] * buf_[k + n];
		}
		double ei = 0.0;
		const int h = static_cast<int> (period * 0.5);
		// 先の方は粒が読んだ所まで(その先は、まだ入力が届いていないことがある)。足りない分は手前へ延ばす
		const int e = std::min (h, static_cast<int> (n * f));
		for (int k = e - 2 * h; k <= e; ++k)
			ei += read (static_cast<double> (k)) * read (static_cast<double> (k));
		ei /= 2 * h + 1;
		eg /= spacing; // 窓を掛けた粒の強さを、間隔 1 つ分あたりにする(粒どうしの重なりで減る分も見込んだ値)
		const double g = std::clamp (std::sqrt ((ei + 1e-12) / (eg + 1e-12)), 0.5, 3.0);
		gain_ += (std::pow (g, amount) - gain_) * 0.5;
		return n;
	}
	double at (int k, int n) const { return buf_[k + n] * gain_; }

private:
	static double window (int k, double lh, double frac)
	{
		return 0.5 + 0.5 * std::cos (3.14159265358979323846 * std::clamp ((k - frac) / lh, -1.0, 1.0));
	}
	std::vector<double> buf_;
	double gain_ = 1.0;
};

struct Mark
{
	int64_t pos;   // 入力の通し番号(整数)
	double fine;   // 1 サンプルより細かい位置(合成ではこちらを使う)
	double period; // その時の周期(サンプル)。無声なら 0
};

// 粒に混ぜる隣の周期。blend = 0 なら混ぜない
struct Neighbor
{
	double fine = 0.0;  // 隣の印の位置
	double blend = 0.0; // 混ぜる割合(0〜0.5)
};

class PitchMarks
{
public:
	void prepare (double sampleRate, uint32_t bufferMask)
	{
		sr_ = sampleRate;
		mask_ = bufferMask;
		lp_.assign (static_cast<size_t> (mask_) + 1, 0.0f);
		lpCoef_ = 1.0 - std::exp (-2.0 * 3.14159265358979323846 * kMarkLpHz / sr_);
		powCoef_ = 1.0 - std::exp (-1.0 / (0.005 * sr_));
		quickHop_ = static_cast<int> (kQuickMs * 0.001 * sr_);
		reset ();
	}
	void reset ()
	{
		std::fill (lp_.begin (), lp_.end (), 0.0f);
		now_ = 0;
		lpState1_ = lpState2_ = 0.0;
		marks_.clear ();
		lastMark_ = 0;
		lastVoiced_ = 0;
		fullPow_ = lowPow_ = 0.0;
		quickLast_ = 0.0;
		quickWait_ = 0;
	}
	void setSensitivity (double db) { sensDb_ = db; }

	// 1 サンプル進める。detected = この入力で検出(tracker)の結果が新しくなったか。
	// from: ここより前(入力の時刻)は合成が済んでいるので、印を付け直さない。
	// 戻り値: 検出より先に、短い窓で声の出だしを見つけたときの周期(無ければ 0)
	double push (double x, const PitchTracker& tracker, bool detected, double from, int latency)
	{
		lpState1_ += (x - lpState1_) * lpCoef_;
		lpState2_ += (lpState1_ - lpState2_) * lpCoef_;
		lp_[static_cast<uint32_t> (now_) & mask_] = static_cast<float> (lpState2_);
		++now_;
		fullPow_ += (x * x - fullPow_) * powCoef_;
		lowPow_ += (lpState2_ * lpState2_ - lowPow_) * powCoef_;
		const bool lastIsVoiced = !marks_.empty () && marks_.back ().period > 0.0;
		double quick = 0.0;
		if (tracker.voiced ())
		{
			quickWait_ = 0;
			if (detected)
			{
				if (!lastIsVoiced)
					backfill (tracker.periodSamples (), from);
				lastVoiced_ = now_ - 1;
			}
		}
		else if (++quickWait_ >= quickHop_)
		{
			quickWait_ = 0;
			quick = quickPeriod ();
			if (quick > 0.0)
			{
				lastVoiced_ = now_ - 1;
				if (!lastIsVoiced)
					backfill (quick, from);
				else
					quick = 0.0; // 印は続いているので、知らせなくてよい
			}
		}
		place (tracker, latency);
		return quick;
	}
	void dropBefore (double pos)
	{
		while (!marks_.empty () && marks_.front ().pos < static_cast<int64_t> (pos))
			marks_.pop_front ();
	}
	const std::deque<Mark>& marks () const { return marks_; }

	// 合成の印 ts に粒を置くとき、いちばん近い分析の印 best と混ぜる、反対側の隣の印。
	// 音程を上げるときは同じ周期を続けて使うので、周期ごとの違いが「元の高さの濁り」として残る。
	// 2 つの印の間に置く粒は、位置に応じて混ぜてなめらかにつなぐ。
	// reach = 粒が印から先に読む長さ、newest = 届いている最後の入力、ratio = 音程の倍率
	Neighbor neighbor (const Mark& best, double ts, double reach, double newest, double ratio) const
	{
		Neighbor r;
		if (best.period <= 0.0 || ratio <= 1.0)
			return r;
		const Mark* other = nullptr;
		for (const Mark& mk : marks_)
		{
			if (mk.period < kBlendPeriod * best.period || mk.period * kBlendPeriod > best.period || (ts >= best.fine ? mk.fine <= best.fine : mk.fine >= best.fine))
				continue;
			if (!other || std::fabs (mk.fine - ts) < std::fabs (other->fine - ts))
				other = &mk;
		}
		if (!other || std::fabs (other->fine - best.fine) >= 1.4 * best.period || other->fine + reach + 3.0 > newest)
			return r;
		r.fine = other->fine;
		// 動かす量が 1 半音より小さいときは、少しずつ弱める
		r.blend = std::min (1.0, std::log2 (ratio) * 12.0) * std::clamp (std::fabs (ts - best.fine) / std::fabs (other->fine - best.fine), 0.0, 0.5);
		return r;
	}

private:
	void place (const PitchTracker& tracker, int latency);
	bool holdMark (int64_t newest, bool& wait);
	void backfill (double P, double from);
	double quickPeriod ();
	int64_t matchPeriod (int64_t ref, int64_t pred, int range, int half, double& corr, double* fine = nullptr) const;

	double sr_ = 48000.0, sensDb_ = -50.0;
	std::vector<float> lp_; // 低域通過した入力
	uint32_t mask_ = 0;
	int64_t now_ = 0;       // 次に書く入力の通し番号
	double lpState1_ = 0.0, lpState2_ = 0.0, lpCoef_ = 0.0, powCoef_ = 0.0;
	std::deque<Mark> marks_;
	int64_t lastMark_ = 0;
	int64_t lastVoiced_ = 0;              // 周期が見つかった最後の時刻
	double fullPow_ = 0.0, lowPow_ = 0.0; // 全帯域と低域の強さ(声か子音かの目安)
	double quickLast_ = 0.0;              // 前回、短い窓で見つけた周期
	int quickWait_ = 0, quickHop_ = 192;
};

// pred の前後 range の中で、ref のまわり(±half)の波形といちばん似ている所
inline int64_t PitchMarks::matchPeriod (int64_t ref, int64_t pred, int range, int half, double& corr, double* fine) const
{
	auto at = [this] (int64_t i) { return static_cast<double> (lp_[static_cast<uint32_t> (i) & mask_]); };
	double rr = 0.0;
	for (int j = -half; j <= half; ++j)
		rr += at (ref + j) * at (ref + j);
	corr = -1.0;
	int64_t best = pred;
	double prev = 0.0, left = 0.0, right = 0.0;
	bool wantRight = false;
	for (int64_t k = pred - range; k <= pred + range; ++k)
	{
		double xy = 0.0, yy = 0.0;
		for (int j = -half; j <= half; ++j)
		{
			const double y = at (k + j);
			xy += at (ref + j) * y;
			yy += y * y;
		}
		const double c = xy / std::sqrt (rr * yy + 1e-20);
		if (wantRight)
		{
			right = c;
			wantRight = false;
		}
		if (c > corr)
		{
			corr = c;
			best = k;
			left = prev;
			wantRight = true;
		}
		prev = c;
	}
	if (fine)
	{
		// 山の頂点を放物線で求める(端の値のときは整数のまま)
		const double den = left - 2.0 * corr + right;
		const bool inside = best > pred - range && best < pred + range;
		*fine = static_cast<double> (best) + (inside && den < -1e-12 ? std::clamp (0.5 * (left - right) / den, -0.5, 0.5) : 0.0);
	}
	return best;
}

// 検出が無声になっても、波形が前の周期とよく似ていれば有声の印を続ける。
// 続けないと、声の途中で短い間だけ元の高さの音が出て、ぶつぶつ切れて聞こえる
inline bool PitchMarks::holdMark (int64_t newest, bool& wait)
{
	wait = false;
	if (marks_.empty () || marks_.back ().pos != lastMark_ || marks_.back ().period <= 0.0 || lowPow_ < kHoldLow * fullPow_ ||
	    lastMark_ - lastVoiced_ > static_cast<int64_t> (kHoldMs * 0.001 * sr_))
		return false;
	const double P = marks_.back ().period;
	const int half = static_cast<int> (P * 0.5), range = static_cast<int> (P * kHoldRange);
	const int64_t pred = lastMark_ + static_cast<int64_t> (std::lround (P));
	if (pred + range + half > newest)
	{
		wait = true;
		return false;
	}
	double e = 0.0;
	for (int64_t k = pred - half; k <= pred + half; ++k)
		e += static_cast<double> (lp_[static_cast<uint32_t> (k) & mask_]) * lp_[static_cast<uint32_t> (k) & mask_];
	if (10.0 * std::log10 (e / (2 * half + 1) + 1e-20) < sensDb_)
		return false;
	double corr = 0.0;
	double fine = 0.0;
	const int64_t best = matchPeriod (lastMark_, pred, range, half, corr, &fine);
	if (corr < kHoldCorr)
		return false;
	const double refFrac = marks_.back ().fine - static_cast<double> (lastMark_);
	const double d = std::max (1.0, fine + refFrac - marks_.back ().fine);
	marks_.back ().period = d;
	marks_.push_back ({best, fine + refFrac, d});
	lastMark_ = best;
	return true;
}

// 短い窓で周期を探す(検出が無声の間だけ使う)。2 回続けて同じ周期が見つかったら、その周期。無ければ 0。
// 検出(窓 32ms)は、出だしと音程が速く動く所で決まるのが遅い
inline double PitchMarks::quickPeriod ()
{
	const int step = std::max (1, static_cast<int> (sr_ / 12000.0)); // 800Hz 以下なので間引いて計算する
	const int64_t newest = now_ - 1;
	const double last = quickLast_;
	quickLast_ = 0.0;
	if (lowPow_ < kQuickLow * fullPow_ || 10.0 * std::log10 (lowPow_ + 1e-20) < sensDb_)
		return 0.0;
	auto at = [this] (int64_t i) { return static_cast<double> (lp_[static_cast<uint32_t> (i) & mask_]); };
	constexpr int kMaxLags = 200;
	double c[kMaxLags];
	const int t0 = static_cast<int> (sr_ * 0.0015 / step), t1 = std::min (kMaxLags - 1, static_cast<int> (kMarkMaxPeriodMs * 0.001 * sr_ / step));
	const int minWin = static_cast<int> (kQuickWinMs * 0.001 * sr_ / step);
	double peak = 0.0;
	for (int t = t0; t <= t1; ++t)
	{
		double xy = 0.0, xx = 0.0, yy = 0.0;
		const int w = std::max (t, minWin);
		for (int j = 0; j < w; ++j)
		{
			const double a = at (newest - static_cast<int64_t> (j) * step), b = at (newest - static_cast<int64_t> (j + t) * step);
			xy += a * b;
			xx += a * a;
			yy += b * b;
		}
		c[t] = xy / std::sqrt (xx * yy + 1e-20);
		peak = std::max (peak, c[t]);
	}
	// 周期の整数倍も同じくらい似るので、いちばん短い山を選ぶ
	for (int t = t0 + 1; t < t1; ++t)
		if (c[t] >= kQuickCorr && c[t] >= 0.93 * peak && c[t] >= c[t - 1] && c[t] > c[t + 1])
		{
			quickLast_ = static_cast<double> (t) * step;
			break;
		}
	return last > 0.0 && quickLast_ > 0.0 && std::fabs (quickLast_ / last - 1.0) < 0.20 ? quickLast_ : 0.0;
}

// 声の出だし: 検出が決まるのは声が始まって少したってから。それまでに置いた無声の印のうち、
// まだ出力していない所を、波形が似ている範囲で有声の印に置き換える
inline void PitchMarks::backfill (double P, double from)
{
	const int64_t newest = now_ - 1;
	const int half = static_cast<int> (P * 0.5), range = static_cast<int> (P * kHoldRange);
	Mark tmp[48];
	int n = 0;
	int64_t pos = newest - half - static_cast<int64_t> (P * 0.5);
	for (int64_t k = pos - half; k <= pos + half; ++k)
		if (lp_[static_cast<uint32_t> (k) & mask_] > lp_[static_cast<uint32_t> (pos) & mask_])
			pos = k;
	tmp[n++] = {pos, static_cast<double> (pos), P};
	while (n < 48)
	{
		const int64_t pred = pos - static_cast<int64_t> (std::lround (P));
		if (static_cast<double> (pred) < from - P || pred - range - half <= 0)
			break;
		double corr = 0.0;
		double fine = 0.0;
		const int64_t q = matchPeriod (pos, pred, range, half, corr, &fine);
		if (corr < kHoldCorr)
			break;
		fine += tmp[n - 1].fine - static_cast<double> (pos);
		tmp[n] = {q, fine, std::max (1.0, tmp[n - 1].fine - fine)};
		++n;
		pos = q;
	}
	while (!marks_.empty () && marks_.back ().pos > pos - half)
		marks_.pop_back ();
	lastMark_ = tmp[0].pos;
	while (n > 0)
		marks_.push_back (tmp[--n]);
}

// 分析の印を、データがそろった所まで置く
inline void PitchMarks::place (const PitchTracker& tracker, int latency)
{
	const int64_t newest = now_ - 1;
	const double maxP = kMarkMaxPeriodMs * 0.001 * sr_;
	const double unv = kMarkUnvoicedMs * 0.001 * sr_;
	for (;;)
	{
		const bool voiced = tracker.voiced ();
		const double P = voiced ? tracker.periodSamples () : 0.0;
		// 印が古すぎる(出だし・リセットの直後)なら、今の近くからやり直す
		if (lastMark_ < newest - static_cast<int64_t> (latency + 3 * maxP))
			lastMark_ = newest - static_cast<int64_t> (latency + 2 * maxP);
		if (!voiced)
		{
			bool wait = false;
			if (holdMark (newest, wait))
				continue;
			if (wait)
				return;
		}
		if (voiced)
		{
			const int64_t pred = lastMark_ + static_cast<int64_t> (std::lround (P));
			const int64_t half = static_cast<int64_t> (P * 0.25);
			// 似ている度合いを測るには、印の後ろ半周期ぶんの波形も要る。遅延が短くて待てないときは、山の位置だけで決める
			const bool track = latency > kTrackLatency * P;
			const int hw = static_cast<int> (P * 0.5), range = static_cast<int> (P * kTrackRange);
			if (pred + (track ? std::max<int64_t> (half, range + hw) : half) > newest)
				return;
			int64_t best = pred;
			float bestV = -1e30f;
			for (int64_t k = pred - half; k <= pred + half; ++k)
			{
				const float v = lp_[static_cast<uint32_t> (k) & mask_];
				if (v > bestV)
				{
					bestV = v;
					best = k;
				}
			}
			if (best <= lastMark_)
				best = pred;
			double fine = static_cast<double> (best);
			if (track && !marks_.empty () && marks_.back ().pos == lastMark_ && marks_.back ().period > 0.0)
			{
				// 前の周期といちばん似ている所に置く(山の位置だけで決めると、周期ごとに細かく揺れて声がざらつく)
				double corr = 0.0, f = 0.0;
				const int64_t q = matchPeriod (lastMark_, pred, range, hw, corr, &f);
				if (corr >= kTrackCorr)
				{
					f += marks_.back ().fine - static_cast<double> (lastMark_);
					f += kTrackPull * std::clamp (static_cast<double> (best - q), -0.25 * P, 0.25 * P);
					fine = f;
					best = static_cast<int64_t> (std::lround (f));
				}
			}
			// 1 つ前の印の周期を、実際の間隔に置き換える(検出結果は少し前の音程なので、
			// ビブラートやしゃくりでは遅れる。実際の波形の間隔なら、その時刻の音程になる)
			if (!marks_.empty () && marks_.back ().pos == lastMark_ && marks_.back ().period > 0.0)
			{
				const double d = fine - marks_.back ().fine;
				if (d > 0.7 * P && d < 1.4 * P)
					marks_.back ().period = d;
			}
			marks_.push_back ({best, fine, P});
			lastMark_ = best;
		}
		else
		{
			const int64_t pred = lastMark_ + static_cast<int64_t> (unv);
			if (pred > newest)
				return;
			marks_.push_back ({pred, static_cast<double> (pred), 0.0});
			lastMark_ = pred;
		}
	}
}

} // namespace Tune
