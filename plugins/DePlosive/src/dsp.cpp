// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include <algorithm>
#include <cmath>

namespace DePlosive {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr int kStep = 16;               // 判定の間隔(サンプル)
constexpr double kMinHold = 0.050;      // 発動したら最短この時間は下げる(秒)
constexpr double kMaxHold = 0.150;      // 最長(秒)
constexpr double kHystDb = 3.0;
constexpr double kGustSec = 0.400;      // 吹かれの頭からこの間は、続く風なら急な立ち上がりがなくても発動する(秒)
constexpr double kSubMarginDb = -2.0;   // 70Hz 以下と 90〜250Hz の差の下限
constexpr double kStrongDb = 4.5;       // 比率がしきい値をこれ以上超えたら、70Hz 以下の確認を甘くする
constexpr double kStrongSubMarginDb = -8.0; // そのときの 70Hz 以下と 90〜250Hz の差の下限(低い声の出だしは -10 以下)
constexpr double kShelfHz = 130.0;
constexpr double kLookaheadSec = 0.008; // 先読み(サンプルレートによらず時間で一定)
constexpr double kDetectHz = 120.0;    // 検出に使う低域の上限
constexpr double kTiny = 1e-20;

double coef (double sec, double sr) { return 1.0 - std::exp (-1.0 / (sec * sr)); }
double toDb (double p) { return 10.0 * std::log10 (p + kTiny); }

// 敏感さ(%) → しきい値
double riseDb (double sens) { return 12.0 - 0.08 * sens; }  // 50% で 8dB
double ratioDb (double sens) { return 14.0 - 0.12 * sens; } // 50% で 8dB
double floorDb (double sens) { return -45.0 - 0.15 * sens; } // 50% で -52.5dBFS
} // namespace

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
	lowHp_ = highpass (20.0, 0.7071, sr_);
	// 検出の低域の上限は 120Hz(2 次)。次数を上げると遅れが増え、破裂音の頭を逃す
	lowLp_ = lowpass (kDetectHz, 0.7071, sr_);
	subLp_ = lowpass (70.0, 0.7071, sr_);
	upHp_ = highpass (90.0, 0.7071, sr_);
	upLp_ = lowpass (250.0, 0.7071, sr_);
	midHp_ = highpass (300.0, 0.7071, sr_);
	midLp_ = lowpass (3000.0, 0.7071, sr_);
	aAtt_ = coef (0.0005, sr_);
	aRel_ = coef (0.015, sr_);
	aSlow_ = coef (0.060, sr_);
	aRefUp_ = coef (0.25, sr_ / kStep);
	aRefDown_ = coef (4.0, sr_ / kStep);
	aGainAtt_ = coef (0.0007, sr_);
	aGainRel_ = coef (0.015, sr_);
	shelfTan_ = std::tan (kPi * kShelfHz / sr_);
	delay_ = std::max (1, static_cast<int> (std::lround (kLookaheadSec * sr_)));
	for (auto& l : line_)
		l.assign (static_cast<size_t> (delay_), 0.0f);
	lowLine_.assign (static_cast<size_t> (delay_), 0.0f);
	reset ();
}

void Dsp::reset ()
{
	lowHp_.clear ();
	lowLp_.clear ();
	midHp_.clear ();
	subLp_.clear ();
	upHp_.clear ();
	upLp_.clear ();
	midLp_.clear ();
	lowFast_ = midFast_ = lowSlow_ = subFast_ = upFast_ = 0.0;
	refRatioDb_ = 0.0;
	active_ = false;
	activeTime_ = 0.0;
	sinceRise_ = 1.0;
	decimate_ = 0;
	gainDb_ = gainSm_ = 0.0;
	appliedGainDb_ = 1.0;
	for (int c = 0; c < kMaxChannels; ++c)
		ic1_[c] = ic2_[c] = 0.0;
	for (auto& l : line_)
		std::fill (l.begin (), l.end (), 0.0f);
	std::fill (lowLine_.begin (), lowLine_.end (), 0.0f);
	linePos_ = 0;
	updateShelf ();
}

// 状態変数フィルタの低域シェルフ(A = 10^(dB/40)、DC の利得が dB)
void Dsp::updateShelf ()
{
	if (gainDb_ == appliedGainDb_)
		return;
	appliedGainDb_ = gainDb_;
	const double A = std::pow (10.0, gainDb_ / 40.0);
	const double g = shelfTan_ / std::sqrt (A);
	a1_ = 1.0 / (1.0 + g * (g + shelfK_));
	a2_ = g * a1_;
	a3_ = g * a2_;
	m1_ = shelfK_ * (A - 1.0);
	m2_ = A * A - 1.0;
}

void Dsp::decide ()
{
	const double lowDb = toDb (lowFast_), midDb = toDb (midFast_), slowDb = toDb (lowSlow_);
	const double ratio = lowDb - midDb;
	const double step = kStep / sr_;
	threshDb_ = midDb + refRatioDb_ + ratioDb (p_.sens);
	const bool loud = lowDb > floorDb (p_.sens);
	const double subUpDb = toDb (subFast_) - toDb (upFast_);
	const bool wind = subUpDb > kSubMarginDb; // 声の基本周波数より下が中心 = 息の風
	if (!active_)
	{
		const bool rise = lowDb - slowDb > riseDb (p_.sens);
		// 1 回の吹かれで風が 2 度来ることがある(母音の後の「フッ」)。直前の風で平均が上がっていて、立ち上がりでは拾えない
		sinceRise_ += step;
		const bool gust = wind && sinceRise_ < kGustSec;
		const bool strong = lowDb > threshDb_ + kStrongDb && subUpDb > kStrongSubMarginDb;
		if (loud && lowDb > threshDb_ && (gust || (rise && (wind || strong))))
		{
			if (rise)
				sinceRise_ = 0.0;
			active_ = true;
			activeTime_ = 0.0;
		}
		else if (midDb > floorDb (p_.sens) - 10.0 && !wind)
		{
			// 声の区間(風の間は除く。風で比率が上がると、続く破裂音を取りこぼす): ふだんの比率の「高めの所」を追う(上がるときは 0.25 秒、下がるときは 4 秒)
			//  声の出だしなどで一時的に比率が上がっても、しきい値はそれより上になる
			const double r = std::clamp (ratio, -30.0, 12.0);
			refRatioDb_ += (r - refRatioDb_) * (r > refRatioDb_ ? aRefUp_ : aRefDown_);
		}
	}
	else
	{
		activeTime_ += step;
		sinceRise_ += step;
		// 母音が重なると比率は下がるので、風が続いているかどうかも見る
		const bool sustain = loud && (wind || lowDb > threshDb_ - kHystDb);
		if (activeTime_ >= kMaxHold || (activeTime_ >= kMinHold && !sustain))
			active_ = false;
	}
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m)
{
	if (lowLine_.empty ())
		prepare (sr_); // setupProcessing の前に呼ばれたとき
	const int nc = std::min (numChannels, kMaxChannels);
	const double target = -strengthToDb (p_.strength);
	for (int i = 0; i < numSamples; ++i)
	{
		double x = 0.0;
		for (int c = 0; c < nc; ++c)
			x += static_cast<double> (in[c][i]);
		x /= nc > 0 ? nc : 1;

		const double lo = lowLp_.run (lowHp_.run (x));
		const double mi = midLp_.run (midHp_.run (x));
		const double sb = subLp_.run (lo);
		const double up = upLp_.run (upHp_.run (x));
		const double lp = lo * lo, mp = mi * mi;
		lowFast_ += (lp - lowFast_) * (lp > lowFast_ ? aAtt_ : aRel_);
		midFast_ += (mp - midFast_) * (mp > midFast_ ? aAtt_ : aRel_);
		lowSlow_ += (lp - lowSlow_) * aSlow_;
		const double sp = sb * sb, upp = up * up;
		subFast_ += (sp - subFast_) * (sp > subFast_ ? aAtt_ : aRel_);
		upFast_ += (upp - upFast_) * (upp > upFast_ ? aAtt_ : aRel_);

		if (++decimate_ >= kStep)
		{
			decimate_ = 0;
			decide ();
			m.lowDb = std::max (m.lowDb, static_cast<float> (toDb (lowFast_)));
			m.midDb = std::max (m.midDb, static_cast<float> (toDb (midFast_)));
			m.threshDb = std::max (m.threshDb, static_cast<float> (threshDb_));
		}

		// 利得
		// 2 段の平滑(角を丸めて、利得の変わり目で高い音が出ないように)
		const double goal = (active_ && !p_.bypass) ? target : 0.0;
		gainSm_ += (goal - gainSm_) * (goal < gainSm_ ? aGainAtt_ : aGainRel_);
		gainDb_ += (gainSm_ - gainDb_) * (gainSm_ < gainDb_ ? aGainAtt_ : aGainRel_);
		if (goal == 0.0 && gainSm_ > -0.001 && gainDb_ > -0.001)
			gainSm_ = gainDb_ = 0.0;
		updateShelf ();

		const double loDelayed = lowLine_[static_cast<size_t> (linePos_)];
		lowLine_[static_cast<size_t> (linePos_)] = static_cast<float> (lo);
		for (int c = 0; c < nc; ++c)
		{
			std::vector<float>& line = line_[c];
			const double v0 = line[static_cast<size_t> (linePos_)];
			line[static_cast<size_t> (linePos_)] = static_cast<float> (in[c][i]);
			const double v3 = v0 - ic2_[c];
			const double v1 = a1_ * ic1_[c] + a2_ * v3;
			const double v2 = ic2_[c] + a2_ * ic1_[c] + a3_ * v3;
			ic1_[c] = 2.0 * v1 - ic1_[c];
			ic2_[c] = 2.0 * v2 - ic2_[c];
			double y = v0 + m1_ * v1 + m2_ * v2;
			if (p_.listen && !p_.bypass)
				y = loDelayed;
			out[c][i] = static_cast<T> (y);
		}
		if (++linePos_ >= delay_)
			linePos_ = 0;
		m.reduceDb = std::max (m.reduceDb, static_cast<float> (-gainDb_));
		m.detect = m.detect || active_;
	}
}

template void Dsp::process<float> (float* const*, float* const*, int, int, Meter&);
template void Dsp::process<double> (double* const*, double* const*, int, int, Meter&);

} // namespace DePlosive
