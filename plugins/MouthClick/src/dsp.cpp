// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include <algorithm>
#include <cmath>

namespace MouthClick {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kHighHz = 2500.0;      // 検出に使う高域の下限
constexpr double kHystDb = 8.0;         // 終わりの判定はしきい値からこれだけ下
constexpr double kFloorDb = -70.0;      // これより小さい音では発動しない
constexpr double kIsoMinDb = 12.0;      // 前が静かかを見るしきい値の下限
constexpr double kOffMinDb = 9.0;       // 終わりの判定はふだんよりこれ以上(雑音のゆらぎで終わらないことがないように)
constexpr double kVowelRiseDb = 6.0;    // 直後の声の帯域がこれだけ上がったら子音のアタック
constexpr double kQuietDb = 21.0;       // 最近の声の帯域の最大が、声の大きさの目安よりこれだけ小さい所(静かな所)だけ直す
constexpr double kHoldFallDb = 150.0;   // 「最近の声の帯域の最大」が下がる速さ(毎秒)。声が止まって約 0.15 秒は触らない
constexpr double kPeakOverDb = 9.0;     // 山の最大が、直前の高域の平均よりこれ以上大きいときだけ(息の雑音で発動しない)
constexpr double kNearFloorDb = 6.0;    // 直後の声の帯域が雑音の大きさからこれ以内なら、声は続いていない
constexpr double kFloorBelowVoiceDb = 12.0; // 雑音の目安は声の大きさの目安よりこれ以上小さくしておく
constexpr double kVoicedAfterDb = 20.0; // 直後の声の帯域が、声の大きさの目安からこれ以内なら声が続いている
constexpr double kVowelFloorDb = -55.0; // かつこれより大きいとき

double coef (double sec, double sr) { return 1.0 - std::exp (-1.0 / (sec * sr)); }
double dbToPow (double db) { return std::pow (10.0, db / 10.0); }
// 敏感さ(%) → しきい値(dB)
double threshDb (double sens) { return std::max (10.0, 26.0 - 0.24 * sens); } // 0% で 26dB、50% で 14dB、67% 以上で 10dB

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
	auto ms = [this] (double v) { return std::max (1, static_cast<int> (std::lround (v * 0.001 * sr_))); };
	delay_ = ms (lookaheadMs (mode_)); // サンプルレートによらず時間で一定
	fade_ = ms (mode_ == kModeSong ? 2.0 : 1.0);
	afterMax_ = ms (16.0);
	margin_ = ms (1.0);
	guard_ = ms (2.0);
	maxClick_ = ms (30.0);
	isolation_ = ms (5.0);
	riseMax_ = ms (3.0);
	minAfter_ = ms (mode_ == kModeSong ? 6.0 : 1.0); // Talk は先読みが短いので、見える所までで判断する
	preRoll_ = ms (0.5);
	hp1_ = highpass (kHighHz, 0.5412, sr_);
	hp2_ = highpass (kHighHz, 1.3066, sr_);
	midHp_ = highpass (300.0, 0.7071, sr_);
	midLp_ = lowpass (3000.0, 0.7071, sr_);
	aFastAtt_ = coef (0.0001, sr_);
	aFastRel_ = coef (0.0007, sr_);
	aFastSm_ = coef (0.002, sr_);
	aBgDown_ = coef (0.080, sr_);
	aBgUp_ = coef (0.400, sr_);
	aBgLong_ = coef (0.050, sr_);
	aMid_ = coef (0.0015, sr_);
	aMidSlow_ = coef (0.010, sr_);
	aVoiceUp_ = coef (0.050, sr_);
	aVoiceDown_ = coef (3.0, sr_);
	aFloorDown_ = coef (0.050, sr_);
	aFloorUp_ = coef (10.0, sr_);
	aHighAvg_ = coef (0.010, sr_);
	holdDecay_ = dbToPow (-kHoldFallDb / sr_);
	aActive_ = coef (0.005, sr_);
	// 過去の音: 先読み + 予測に使う前後 + 区間の最大 を余裕を持って入れる
	size_t size = 1;
	while (size < static_cast<size_t> (sr_ * 0.2))
		size <<= 1;
	for (auto& r : ring_)
		r.assign (size, 0.0f);
	ringMask_ = static_cast<long long> (size - 1);
	reset ();
}

void Dsp::setMode (int mode)
{
	if (mode == mode_)
		return;
	mode_ = mode;
	prepare (sr_);
}

void Dsp::reset ()
{
	for (auto& r : ring_)
		std::fill (r.begin (), r.end (), 0.0f);
	pos_ = 0;
	hp1_.clear ();
	hp2_.clear ();
	midHp_.clear ();
	midLp_.clear ();
	midHold_ = holdAtRun_ = highAvg_ = highPre_ = highPeak_ = 0.0;
	fast_ = fastSm_ = mid_ = midSlow_ = voiceRef_ = 0.0;
	midFloor_ = 1e-6;
	bg_ = 1e-6; // 始めは -60dB から下がって合わせる
	state_ = kIdle;
	above_ = isoAbove_ = false;
	runStart_ = 0;
	lastAbove_ = -1000000;
	gapBefore_ = 0;
	below_ = 0;
	evHead_ = evCount_ = 0;
	activeSm_ = p_.bypass ? 0.0 : 1.0;
}

// クリックの前が静かか(声の大きさの目安がまだ無いときも静かとみなす)
bool Dsp::quiet () const
{
	return voiceRef_ < dbToPow (kVowelFloorDb) || holdAtRun_ < voiceRef_ * dbToPow (-kQuietDb);
}

void Dsp::detect (double x)
{
	const double h = hp2_.run (hp1_.run (x));
	const double hp = h * h;
	fast_ += (hp - fast_) * (hp > fast_ ? aFastAtt_ : aFastRel_);
	highAvg_ += (hp - highAvg_) * aHighAvg_;
	const double mi = midLp_.run (midHp_.run (x));
	mid_ += (mi * mi - mid_) * aMid_;
	midSlow_ += (mi * mi - midSlow_) * aMidSlow_;
	midHold_ = std::max (midSlow_, midHold_ * holdDecay_);
	// 声の大きさの目安(声の帯域の大きい所を追う。上げ 50ms、下げ 3 秒)
	voiceRef_ += (midSlow_ - voiceRef_) * (midSlow_ > voiceRef_ ? aVoiceUp_ : aVoiceDown_);
	// 声の帯域の雑音の大きさ(小さい所を追う。下げ 50ms、上げ 2 秒)
	midFloor_ = std::max (1e-14, midFloor_ + (midSlow_ - midFloor_) * (midSlow_ < midFloor_ ? aFloorDown_ : aFloorUp_));
	midFloor_ = std::min (midFloor_, voiceRef_ * dbToPow (-kFloorBelowVoiceDb)); // 長い母音で雑音の目安が上がりきらないように

	const double t = threshDb (p_.sens);
	const double on = bg_ * dbToPow (t), off = bg_ * dbToPow (std::max (t - kHystDb, kOffMinDb));
	threshDb_ = 10.0 * std::log10 (std::max (on, dbToPow (kFloorDb)));
	const bool nowAbove = fast_ > off;
	if (nowAbove && !above_)
	{
		runStart_ = pos_;
		midAtRun_ = midSlow_; // 山が始まる前の声の帯域(クリックそのものが混ざる前)
		holdAtRun_ = midHold_;
		highPre_ = highAvg_;
	}
	above_ = nowAbove;
	// 前が静かかどうかは、雑音のゆらぎで崩れないよう、もう少し高いしきい値で見る
	const bool isoAbove = fast_ > bg_ * dbToPow (std::max (t - 4.0, kIsoMinDb));
	if (isoAbove && !isoAbove_)
		gapBefore_ = pos_ - lastAbove_;
	if (isoAbove)
		lastAbove_ = pos_;
	isoAbove_ = isoAbove;

	// ふだんの大きさ(静かな所)は、山の間とクリックの間は追わない
	fastSm_ += (fast_ - fastSm_) * aFastSm_;
	if (state_ == kIdle && !nowAbove)
		bg_ = std::max (1e-14, bg_ + (fastSm_ - bg_) * (fastSm_ < bg_ ? aBgDown_ : aBgUp_));
	else if (state_ == kLong)
		bg_ += (fastSm_ - bg_) * aBgLong_; // 続く音(サ行・雑音)なら、ふだんの大きさの方を上げて追いつく

	switch (state_)
	{
		case kIdle:
			if (nowAbove && fast_ > on && fast_ > dbToPow (kFloorDb) && pos_ - runStart_ <= riseMax_ &&
			    gapBefore_ >= isolation_ && quiet ())
			{
				state_ = kInClick;
				clickStart_ = runStart_ - preRoll_;
				below_ = 0;
				midPre_ = midAtRun_;
				highPeak_ = fast_;
			}
			break;
		case kInClick:
			highPeak_ = std::max (highPeak_, fast_);
			if (!nowAbove)
			{
				if (++below_ >= guard_)
				{
					clickEnd_ = pos_ - guard_ + 1;
					state_ = kWaiting;
				}
			}
			else
				below_ = 0;
			if (state_ == kInClick && pos_ - clickStart_ > maxClick_)
			{
				state_ = kLong;
				below_ = 0;
			}
			break;
		case kWaiting:
		{
			// すぐ次の山(「ネチャッ」のような続けざまの音)は、同じクリックとして延ばす
			if (fast_ > on && pos_ - clickStart_ <= maxClick_)
			{
				state_ = kInClick;
				below_ = 0;
				break;
			}
			const long long a = clickStart_ - fade_;
			const long long deadline = a + delay_ - 1; // これを過ぎると下げ始めがもう出てしまう
			if (pos_ >= std::min (clickEnd_ + afterMax_, deadline))
			{
				if (pos_ < clickEnd_ + minAfter_)
					state_ = kIdle; // 長すぎて、後ろの音を見る前に出てしまう。触らない
				else
					decide ();
			}
			break;
		}
		case kLong:
			if (!nowAbove)
			{
				if (++below_ >= guard_)
					state_ = kIdle;
			}
			else
				below_ = 0;
			break;
	}
}

void Dsp::decide ()
{
	state_ = kIdle;
	if (highPeak_ < highPre_ * dbToPow (kPeakOverDb))
		return; // 息などの雑音のゆらぎ
	// 見ていた区間の最後(約 1.5ms)の声の帯域。クリックそのものの残りが消えた所で比べる
	const double after = mid_;
	// 直後に母音が始まった、または直後も声が続いている(話している・歌っている最中の子音)
	if ((after > midPre_ * dbToPow (kVowelRiseDb) && after > dbToPow (kVowelFloorDb)) ||
	    (voiceRef_ > dbToPow (kVowelFloorDb) && after > voiceRef_ * dbToPow (-kVoicedAfterDb) &&
	     after > midFloor_ * dbToPow (kNearFloorDb)))
	{
		++skipped_; // 子音のアタック
		return;
	}
	pushEvent (clickStart_ - fade_, clickEnd_ + margin_);
	++repairs_;
}

void Dsp::pushEvent (long long a, long long b)
{
	if (evCount_ >= kMaxEvents)
		return;
	Event& e = events_[(evHead_ + evCount_) % kMaxEvents];
	e.a = std::max (a, outPos () + 1); // もう出してしまった所は下げられない
	e.b = std::max (b, e.a + fade_);
	++evCount_;
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m)
{
	if (ring_[0].empty ())
		prepare (sr_); // setupProcessing の前に呼ばれたとき
	const int nc = std::min (numChannels, kMaxChannels);
	numCh_ = std::max (1, nc);
	const double activeGoal = p_.bypass ? 0.0 : 1.0;
	const double minGain = std::pow (10.0, -kMaxDepthDb * std::clamp (p_.amount, 0.0, 100.0) / 100.0 / 20.0);
	for (int i = 0; i < numSamples; ++i)
	{
		double x = 0.0;
		for (int c = 0; c < nc; ++c)
		{
			const float v = static_cast<float> (in[c][i]);
			ring_[c][static_cast<size_t> (pos_ & ringMask_)] = v;
			x += v;
		}
		x /= nc > 0 ? nc : 1;
		detect (x);
		m.highDb = std::max (m.highDb, static_cast<float> (10.0 * std::log10 (fast_ + 1e-20)));
		m.threshDb = std::max (m.threshDb, static_cast<float> (threshDb_));

		// 出力: delay_ サンプル前の音
		const long long n = outPos ();
		while (evCount_ > 0 && n >= events_[evHead_].b + fade_)
		{
			evHead_ = (evHead_ + 1) % kMaxEvents;
			--evCount_;
		}
		// 下げる割合 w(0 = そのまま、1 = いちばん下げる)。前後は余弦のフェード
		double w = 0.0;
		for (int k = 0; k < evCount_ && k < 2; ++k)
		{
			const Event& e = events_[(evHead_ + k) % kMaxEvents];
			if (n < e.a)
				continue;
			double v = 1.0;
			if (n < e.a + fade_)
				v = 0.5 - 0.5 * std::cos (kPi * static_cast<double> (n - e.a) / fade_);
			if (n >= e.b)
				v = std::min (v, 0.5 + 0.5 * std::cos (kPi * std::min (1.0, static_cast<double> (n - e.b) / fade_)));
			w = std::max (w, v);
		}
		activeSm_ += (activeGoal - activeSm_) * aActive_;
		const double wa = w * activeSm_;
		// 利得は dB で動かす(深いときにフェードの途中が急にならないように)
		const double gain = std::pow (minGain, wa);
		if (wa > 0.01)
			m.repairing = true;
		for (int c = 0; c < nc; ++c)
		{
			const double xv = n >= 0 ? hist (c, n) : 0.0;
			const double y = (p_.listen && !p_.bypass) ? xv * w : xv * gain; // 聞く: 検出した区間だけ
			out[c][i] = static_cast<T> (y);
		}
		++pos_;
	}
}

template void Dsp::process<float> (float* const*, float* const*, int, int, Meter&);
template void Dsp::process<double> (double* const*, double* const*, int, int, Meter&);

} // namespace MouthClick
