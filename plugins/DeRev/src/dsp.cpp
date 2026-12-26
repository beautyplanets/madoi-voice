// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include <algorithm>
#include <cmath>

namespace DeRev {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kMaxLateSec = 0.25;  // 減り方を見る間隔の最大
// 減り方を見る間隔: 残響時間の 1/6(50〜250ms)。長い部屋ほど長く見ないと、残響のゆらぎに埋もれて減り方が分からない
double lateSecFor (double rt) { return std::clamp (rt / 6.0, 0.05, kMaxLateSec); }
constexpr double kBoxThreshDb = 3.0;  // 箱鳴りの突き出しのしきい値
constexpr double kBoxNoRingDb = 4.0;  // 部屋で鳴っている証拠が無いとき、しきい値に足す量
constexpr double kRingFullDb = 1.5;   // 声の後の突き出しが、声の最中よりこれだけ大きければ証拠は十分
constexpr double kBoxSlope = 2.0;
constexpr double kBoxQ = 1.0;
constexpr int kStep = 16;
constexpr double kTiny = 1e-20;

double coef (double sec, double sr) { return 1.0 - std::exp (-1.0 / (sec * sr)); }
double toDb (double p) { return 10.0 * std::log10 (p + kTiny); }
int fftIndex (int n)
{
	int i = 0;
	for (int s = kMinFft; s < n; s *= 2)
		++i;
	return i;
}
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

void Dsp::prepare (double sampleRate)
{
	sr_ = sampleRate;
	// 使う長さすべての FFT と、いちばん大きい入れ物を先に用意する(処理中に確保しないため)
	size_t histCap = 0;
	for (int i = 0, s = kMinFft; s <= kMaxFft; s *= 2, ++i)
	{
		ffts_[i].init (s);
		const int hop = s / 4;
		const int frames = std::max (1, static_cast<int> (std::lround (kMaxLateSec * sr_ / hop))) + 1;
		histCap = std::max (histCap, static_cast<size_t> (frames) * static_cast<size_t> (s / 2 + 1));
	}
	hist_.reserve (histCap);
	win_.reserve (kMaxFft);
	for (int c = 0; c < kMaxChannels; ++c)
	{
		for (auto* v : {&inBuf_[c], &outAcc_[c], &outHop_[c], &re_[c], &im_[c], &dry_[c]})
			v->reserve (kMaxFft);
	}
	for (auto* v : {&mre_, &mim_, &pNow_, &pSmooth_, &gain_, &gTmp_})
		v->reserve (kMaxFft);
	aEnvAtt_ = coef (0.050, sr_ / kStep);
	aEnvRel_ = coef (0.300, sr_ / kStep);
	aCutAtt_ = coef (0.030, sr_ / kStep);
	aCutRel_ = coef (0.200, sr_ / kStep);
	aFast_ = coef (0.010, sr_ / kStep);
	aHoldRel_ = coef (1.5, sr_ / kStep);
	aTail_ = coef (0.3, sr_ / kStep);
	aVoice_ = coef (2.0, sr_ / kStep);
	floorRise_ = std::pow (10.0, 0.05 * kStep / sr_); // 0.5dB/秒
	aActive_ = coef (0.010, sr_);
	detFreq_ = 0.0;
	configure (fftSizeFor (p_.windowMs, sr_));
	reset ();
}

void Dsp::configure (int n)
{
	n_ = n;
	hop_ = n / 4;
	bins_ = n / 2 + 1;
	fft_ = &ffts_[fftIndex (n)];
	roomUsed_ = kSpecRoom.clamp (p_.room);
	histFrames_ = std::max (1, static_cast<int> (std::lround (lateSecFor (roomUsed_) * sr_ / hop_))) + 1;
	win_.resize (static_cast<size_t> (n));
	for (int i = 0; i < n; ++i)
		win_[static_cast<size_t> (i)] = static_cast<float> (std::sqrt (0.5 - 0.5 * std::cos (2.0 * kPi * i / n)));
	// 窓を 2 回かけて N/4 ずつ重ねたときの和で割る
	double s = 0.0;
	for (int i = 0; i < n; i += hop_)
		s += static_cast<double> (win_[static_cast<size_t> (i)]) * win_[static_cast<size_t> (i)];
	norm_ = static_cast<float> (1.0 / s);
	for (int c = 0; c < kMaxChannels; ++c)
	{
		inBuf_[c].assign (static_cast<size_t> (n), 0.0f);
		outAcc_[c].assign (static_cast<size_t> (n), 0.0f);
		outHop_[c].assign (static_cast<size_t> (hop_), 0.0f);
		re_[c].assign (static_cast<size_t> (n), 0.0f);
		im_[c].assign (static_cast<size_t> (n), 0.0f);
		dry_[c].assign (static_cast<size_t> (n), 0.0f);
	}
	mre_.assign (static_cast<size_t> (n), 0.0f);
	mim_.assign (static_cast<size_t> (n), 0.0f);
	pNow_.assign (static_cast<size_t> (bins_), 0.0f);
	pSmooth_.assign (static_cast<size_t> (bins_), 0.0f);
	gain_.assign (static_cast<size_t> (bins_), 1.0f);
	gTmp_.assign (static_cast<size_t> (bins_), 1.0f);
	hist_.assign (static_cast<size_t> (histFrames_) * static_cast<size_t> (bins_), 0.0f);
	histPos_ = 0;
	fill_ = 0;
	outPos_ = 0;
	dryPos_ = 0;
}

// 減り方を見る間隔を変える(過去のパワーは消える)
void Dsp::resizeHistory (double room)
{
	roomUsed_ = room;
	histFrames_ = std::max (1, static_cast<int> (std::lround (lateSecFor (room) * sr_ / hop_))) + 1;
	hist_.assign (static_cast<size_t> (histFrames_) * static_cast<size_t> (bins_), 0.0f);
	histPos_ = 0;
}

void Dsp::reset ()
{
	configure (n_);
	for (auto* b : {&bandC1_, &bandC2_, &bandL1_, &bandL2_, &bandH1_, &bandH2_})
		b->clear ();
	envC_ = envL_ = envH_ = 0.0;
	fastC_ = fastL_ = fastH_ = holdSum_ = floorSum_ = 0.0;
	tailStick_ = voiceStick_ = 0.0;
	tailCount_ = voiceCount_ = 0;
	boxCut_ = 0.0;
	appliedBox_ = -1.0;
	for (int c = 0; c < kMaxChannels; ++c)
		bic1_[c] = bic2_[c] = 0.0;
	decimate_ = 0;
	activeSm_ = p_.bypass ? 0.0 : 1.0;
	tailDb_ = 0.0;
	level_ = 0.0;
	updateBox ();
}

void Dsp::setParams (const Params& p)
{
	p_ = p;
	if (!fft_)
		return;
	const int n = fftSizeFor (p_.windowMs, sr_);
	const double room = kSpecRoom.clamp (p_.room);
	if (n != n_)
		configure (n); // 分析窓が変わった: 作り直す(一瞬途切れる)
	else if (std::lround (lateSecFor (room) * sr_ / hop_) != std::lround (lateSecFor (roomUsed_) * sr_ / hop_))
		resizeHistory (room); // 減り方を見る間隔が変わった
	const double f = kSpecBoxFreq.clamp (p_.boxFreq);
	if (std::fabs (f - detFreq_) > 0.5)
	{
		detFreq_ = f;
		const double q = 1.41; // 1 オクターブ幅
		bandC1_ = bandpass (f, q, sr_);
		bandC2_ = bandpass (f, q, sr_);
		bandL1_ = bandpass (f * 0.5, q, sr_);
		bandL2_ = bandpass (f * 0.5, q, sr_);
		bandH1_ = bandpass (f * 2.0, q, sr_);
		bandH2_ = bandpass (f * 2.0, q, sr_);
		tailCount_ = voiceCount_ = 0; // 見る帯域が変わったので、証拠は集め直す
		appliedBox_ = -1.0;
		updateBox ();
	}
}

// 声が止んだ後(直前の大きさから 18dB 以上落ち、部屋のノイズより 10dB 以上大きい所)と声の最中の突き出しを、別々に覚える
void Dsp::trackRing (double c, double l, double h)
{
	fastC_ += (c - fastC_) * aFast_;
	fastL_ += (l - fastL_) * aFast_;
	fastH_ += (h - fastH_) * aFast_;
	const double sum = fastC_ + fastL_ + fastH_;
	holdSum_ += (sum - holdSum_) * (sum > holdSum_ ? aEnvAtt_ : aHoldRel_);
	floorSum_ = std::min (sum, floorSum_ * floorRise_ + kTiny);
	if (fastC_ < 1e-7) // −70dB 以下
		return;
	const double stick = toDb (fastC_) - 0.5 * (toDb (fastL_) + toDb (fastH_));
	auto learn = [stick] (double& v, int& count, double a) {
		// 初めのうちは単純な平均で、早く落ち着かせる
		count = std::min (count + 1, 1 << 20);
		v += (stick - v) * std::max (a, 1.0 / count);
	};
	if (sum < holdSum_ * 0.0158)
	{
		if (sum > floorSum_ * 10.0)
			learn (tailStick_, tailCount_, aTail_);
	}
	else if (sum > holdSum_ * 0.5)
		learn (voiceStick_, voiceCount_, aVoice_);
}

double Dsp::ringEvidence () const
{
	if (tailCount_ == 0 || voiceCount_ == 0)
		return 0.0;
	return std::clamp ((tailStick_ - voiceStick_) / kRingFullDb, 0.0, 1.0);
}

// 箱鳴りのベル型カット(状態変数フィルタ。A = 10^(dB/40))
void Dsp::updateBox ()
{
	if (std::fabs (boxCut_ - appliedBox_) < 0.005 && detFreq_ == appliedFreq_)
		return;
	appliedBox_ = boxCut_;
	appliedFreq_ = detFreq_;
	const double f = detFreq_ > 0.0 ? detFreq_ : kSpecBoxFreq.def;
	const double A = std::pow (10.0, -boxCut_ / 40.0);
	bg_ = std::tan (kPi * f / sr_);
	bk_ = 1.0 / (kBoxQ * A);
	ba1_ = 1.0 / (1.0 + bg_ * (bg_ + bk_));
	ba2_ = bg_ * ba1_;
	ba3_ = bg_ * ba2_;
	bm1_ = bk_ * (A * A - 1.0);
}

// 1 フレーム(N サンプル、N/4 ずつ)の処理
void Dsp::processFrame (int nc)
{
	const int n = n_;
	const double a = std::clamp (p_.tailAmount, 0.0, 100.0) / 100.0;
	// 平均の音のスペクトル
	for (int i = 0; i < n; ++i)
	{
		float s = 0.0f;
		for (int c = 0; c < nc; ++c)
			s += inBuf_[c][static_cast<size_t> (i)];
		mre_[static_cast<size_t> (i)] = s / nc * win_[static_cast<size_t> (i)];
		mim_[static_cast<size_t> (i)] = 0.0f;
	}
	fft_->forward (mre_.data (), mim_.data ());

	// 遅い残響の見積もり: 50ms 前のパワー × その間の減り方
	const double rt = kSpecRoom.clamp (p_.room);
	const double lateSec = (histFrames_ - 1) * static_cast<double> (hop_) / sr_;
	const double decay = std::exp (-2.0 * (3.0 * std::log (10.0) / rt) * lateSec);
	const size_t oldRow = static_cast<size_t> ((histPos_ + 1) % histFrames_) * static_cast<size_t> (bins_); // いちばん古い
	const size_t newRow = static_cast<size_t> (histPos_) * static_cast<size_t> (bins_);
	const double beta = 2.0 * a;
	const double floorGain = std::pow (10.0, -24.0 * a / 20.0);
	// 敏感さ: 残響とみなすのに要る減り方を 2^((50 − 敏感さ)/50) 倍にする(50% で 1 倍 = 版 1 と同じ、100% で半分、0% で 2 倍)
	const double sensK = std::exp2 ((50.0 - p_.sensitivity) / 50.0);
	double eIn = 0.0, eOut = 0.0;
	for (int k = 0; k < bins_; ++k)
	{
		const size_t kk = static_cast<size_t> (k);
		const double p = static_cast<double> (mre_[kk]) * mre_[kk] + static_cast<double> (mim_[kk]) * mim_[kk];
		pNow_[kk] = static_cast<float> (0.5 * pNow_[kk] + 0.5 * p);
		pSmooth_[kk] = static_cast<float> (0.75 * pSmooth_[kk] + 0.25 * p);
		// 50ms の間の減り方 q を見る。部屋の残響の減り方(decay)どおりに減っていれば残響、減っていなければ声(続く音・新しい音)
		const double q = pSmooth_[kk] / (hist_[oldRow + kk] + 1e-12);
		const double rev = std::clamp ((1.0 - q) / ((1.0 - decay) * sensK), 0.0, 1.0); // 残響らしさ
		double g = 1.0 - beta * rev;
		gTmp_[kk] = static_cast<float> (std::clamp (g, floorGain, 1.0));
	}
	// 今のパワーを記録(次に使うのは histFrames_ − 1 フレーム後)
	for (int k = 0; k < bins_; ++k)
		hist_[newRow + static_cast<size_t> (k)] = pSmooth_[static_cast<size_t> (k)];
	histPos_ = (histPos_ + 1) % histFrames_;
	// 下がるときだけ時間方向にもならす
	for (int k = 0; k < bins_; ++k)
	{
		const size_t kk = static_cast<size_t> (k);
		// 周波数方向に 5 本でならす
		float g = 0.0f, wsum = 0.0f;
		for (int d = -2; d <= 2; ++d)
		{
			const int j = std::clamp (k + d, 0, bins_ - 1);
			const float w = d == 0 ? 2.0f : (d == 1 || d == -1 ? 1.5f : 1.0f);
			g += w * gTmp_[static_cast<size_t> (j)];
			wsum += w;
		}
		g /= wsum;
		gain_[kk] = g >= gain_[kk] ? g : 0.5f * gain_[kk] + 0.5f * g;
		const double p = pNow_[kk];
		eIn += p;
		eOut += p * gain_[kk] * gain_[kk];
	}
	tailDb_ = eIn > 1e-12 ? 10.0 * std::log10 (eIn / std::max (eOut, 1e-30)) : 0.0;

	// 各チャンネルに同じ利得をかけて戻す
	for (int c = 0; c < nc; ++c)
	{
		std::vector<float>& re = re_[c];
		std::vector<float>& im = im_[c];
		for (int i = 0; i < n; ++i)
		{
			re[static_cast<size_t> (i)] = inBuf_[c][static_cast<size_t> (i)] * win_[static_cast<size_t> (i)];
			im[static_cast<size_t> (i)] = 0.0f;
		}
		fft_->forward (re.data (), im.data ());
		for (int k = 0; k < n; ++k)
		{
			const int kb = k < bins_ ? k : n - k; // 負の周波数は対称
			const float g = gain_[static_cast<size_t> (kb)];
			// 逆変換は「共役 → 順変換 → 共役」で行う
			re[static_cast<size_t> (k)] *= g;
			im[static_cast<size_t> (k)] *= -g;
		}
		fft_->forward (re.data (), im.data ());
		std::vector<float>& acc = outAcc_[c];
		const float scale = norm_ / static_cast<float> (n);
		for (int i = 0; i < n; ++i)
			acc[static_cast<size_t> (i)] += re[static_cast<size_t> (i)] * win_[static_cast<size_t> (i)] * scale;
		// 先頭の N/4 は出来上がり
		std::copy (acc.begin (), acc.begin () + hop_, outHop_[c].begin ());
		std::copy (acc.begin () + hop_, acc.end (), acc.begin ());
		std::fill (acc.end () - hop_, acc.end (), 0.0f);
		// 入力をずらす
		std::copy (inBuf_[c].begin () + hop_, inBuf_[c].end (), inBuf_[c].begin ());
	}
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m)
{
	if (!fft_)
		prepare (sr_); // setupProcessing の前に呼ばれたとき
	const int nc = std::max (1, std::min (numChannels, kMaxChannels));
	numCh_ = nc;
	const double activeGoal = p_.bypass ? 0.0 : 1.0;
	const double boxMax = kMaxBoxCutDb * std::clamp (p_.boxAmount, 0.0, 100.0) / 100.0;
	for (int i = 0; i < numSamples; ++i)
	{
		double x = 0.0;
		for (int c = 0; c < nc; ++c)
		{
			const float v = static_cast<float> (in[c][i]);
			inBuf_[c][static_cast<size_t> (n_ - hop_ + fill_)] = v;
			x += v;
		}
		x /= nc;
		level_ += (x * x - level_) * 0.001;

		// Box の検出(遅らせる前の音)
		const double cv = bandC2_.run (bandC1_.run (x)), lv = bandL2_.run (bandL1_.run (x)), hv = bandH2_.run (bandH1_.run (x));
		if (++decimate_ >= kStep)
		{
			decimate_ = 0;
			auto follow = [this] (double& e, double v) { e += (v - e) * (v > e ? aEnvAtt_ : aEnvRel_); };
			follow (envC_, cv * cv);
			follow (envL_, lv * lv);
			follow (envH_, hv * hv);
			const double stick = toDb (envC_) - 0.5 * (toDb (envL_) + toDb (envH_));
			const double loud = toDb (envC_) > -70.0 ? 1.0 : 0.0; // 無音では動かさない
			// 敏感さ: 突き出しのしきい値を 3dB(50%)から ±3dB 動かす(100% で 0dB、0% で 6dB)
			// 部屋で鳴っている証拠が無いうちは、しきい値を上げる(声の形を箱鳴りと取り違えないため)
			trackRing (cv * cv, lv * lv, hv * hv);
			const double thr = kBoxThreshDb + (50.0 - p_.sensitivity) * 0.06 + kBoxNoRingDb * (1.0 - ringEvidence ());
			const double t = p_.bypass ? 0.0 : loud * std::clamp ((stick - thr) * kBoxSlope, 0.0, boxMax);
			boxCut_ += (t - boxCut_) * (t > boxCut_ ? aCutAtt_ : aCutRel_);
			if (boxCut_ < 0.001 && t == 0.0)
				boxCut_ = 0.0;
			updateBox ();
			m.boxDb = std::max (m.boxDb, static_cast<float> (boxCut_));
			m.tailDb = std::max (m.tailDb, static_cast<float> (activeSm_ * tailDb_));
			m.levelDb = std::max (m.levelDb, static_cast<float> (toDb (level_)));
		}

		if (++fill_ >= hop_)
		{
			fill_ = 0;
			processFrame (nc);
			outPos_ = 0;
		}
		activeSm_ += (activeGoal - activeSm_) * aActive_;
		for (int c = 0; c < nc; ++c)
		{
			// 同じだけ遅らせた入力(N − 1 サンプル前)
			std::vector<float>& dry = dry_[c];
			const double xd = dry[static_cast<size_t> (dryPos_)];
			dry[static_cast<size_t> (dryPos_)] = static_cast<float> (in[c][i]);
			double y = outHop_[c][static_cast<size_t> (outPos_)];
			// Box(Tail の出力にかける)
			if (boxCut_ > 0.0 || bic1_[c] != 0.0 || bic2_[c] != 0.0)
			{
				const double v3 = y - bic2_[c];
				const double v1 = ba1_ * bic1_[c] + ba2_ * v3;
				const double v2 = bic2_[c] + ba2_ * bic1_[c] + ba3_ * v3;
				bic1_[c] = 2.0 * v1 - bic1_[c];
				bic2_[c] = 2.0 * v2 - bic2_[c];
				y += bm1_ * v1;
			}
			y = activeSm_ * y + (1.0 - activeSm_) * xd; // バイパスは同じ遅れの元の音
			out[c][i] = static_cast<T> ((p_.listen && !p_.bypass) ? xd - y : y);
		}
		dryPos_ = (dryPos_ + 1) % (n_ - 1);
		++outPos_;
	}
}

template void Dsp::process<float> (float* const*, float* const*, int, int, Meter&);
template void Dsp::process<double> (double* const*, double* const*, int, int, Meter&);

} // namespace DeRev
