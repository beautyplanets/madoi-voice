// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "voiceengine.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#ifdef VC_DEBUG_DUMP
#include <cstdio>
#endif

namespace VoiceChanger {

namespace {
constexpr double kPi = 3.14159265358979323846;

int nextPow2 (int n)
{
	int p = 1;
	while (p < n)
		p <<= 1;
	return p;
}

// 2 次の Butterworth ローパス(RBJ)の係数
void lowpassBiquad (double fc, double q, double fs, double b[3], double a[2])
{
	const double w = 2.0 * kPi * fc / fs;
	const double cw = std::cos (w), sw = std::sin (w);
	const double alpha = sw / (2.0 * q);
	const double a0 = 1.0 + alpha;
	b[0] = (1.0 - cw) / 2.0 / a0;
	b[1] = (1.0 - cw) / a0;
	b[2] = b[0];
	a[0] = -2.0 * cw / a0;
	a[1] = (1.0 - alpha) / a0;
}

// 2 次の Butterworth ハイパス(RBJ)の係数
void highpassBiquad (double fc, double q, double fs, double b[3], double a[2])
{
	const double w = 2.0 * kPi * fc / fs;
	const double cw = std::cos (w), sw = std::sin (w);
	const double alpha = sw / (2.0 * q);
	const double a0 = 1.0 + alpha;
	b[0] = (1.0 + cw) / 2.0 / a0;
	b[1] = -(1.0 + cw) / a0;
	b[2] = b[0];
	a[0] = -2.0 * cw / a0;
	a[1] = (1.0 - alpha) / a0;
}

double parab (const double* c, int len, int t)
{
	if (t >= 1 && t < len - 1)
	{
		const double a = c[t - 1], b = c[t], g = c[t + 1];
		const double den = a - 2.0 * b + g;
		if (std::fabs (den) > 1e-12)
			return t + 0.5 * (a - g) / den;
	}
	return static_cast<double> (t);
}

// 中央値(v の先頭 n 個を並べ替える。numpy.median と同じく偶数個なら中央 2 つの平均)
double medianArr (double* v, size_t n)
{
	if (n == 0)
		return 0.0;
	const size_t h = n / 2;
	std::nth_element (v, v + h, v + n);
	const double hi = v[h];
	if (n & 1)
		return hi;
	const double lo = *std::max_element (v, v + h);
	return 0.5 * (lo + hi);
}
double medianOf (std::vector<double>& v, size_t n) { return medianArr (v.data (), n); }
} // namespace

//------------------------------------------------------------------------------
// 構成
//------------------------------------------------------------------------------
VoiceEngine::Geometry VoiceEngine::geometryFor (double sampleRate)
{
	Geometry g;
	g.fs = static_cast<int> (sampleRate + 0.5);
	if (g.fs < 8000)
		g.fs = 48000;
	g.hop = static_cast<int> (g.fs * kHopSec);
	g.tmin = static_cast<int> (g.fs / kF0Max);
	g.tmax = static_cast<int> (g.fs / kF0Min) + 2;
	g.win = std::max (static_cast<int> (g.fs * 0.040), 2 * g.tmax);
	g.yinFft = nextPow2 (g.win + g.tmax + g.win);
	CheapTrickOption opt;
	InitializeCheapTrickOption (g.fs, &opt);
	g.fftWorld = opt.fft_size;
	g.worldHalf = nextPow2 (static_cast<int> (g.fs * 0.085));
	// 遅延: 最新の解析フレームの中心から、その解析に要る最後のサンプルまで(win / 2 + tmax)
	//     + 確定までのフレーム数 + 合成の待ち(2 フレーム + 合成のバッファ) + 余裕 1 フレーム
	g.latency = g.win / 2 + g.tmax + kDelayFrames * g.hop + 3 * g.hop + 64;
	return g;
}

int VoiceEngine::latencySamplesFor (double sampleRate)
{
	return geometryFor (sampleRate).latency;
}

VoiceEngine::VoiceEngine ()
{
	prepare (48000.0);
}

VoiceEngine::~VoiceEngine ()
{
	destroy ();
}

void VoiceEngine::destroy ()
{
	if (synthInit_)
	{
		DestroySynthesizer (&synth_);
		synthInit_ = false;
	}
	if (yinPlans_)
	{
		fft_destroy_plan (yinPlanX_);
		fft_destroy_plan (yinPlanR_);
		fft_destroy_plan (yinPlanInv_);
		yinPlans_ = false;
	}
	delete[] yinXF_;
	delete[] yinRF_;
	yinXF_ = yinRF_ = nullptr;
}

void VoiceEngine::prepare (double sampleRate)
{
	destroy ();
	g_ = geometryFor (sampleRate);
	latency_ = g_.latency;
	// 実測では 1 点あたり約 660 バイト。余裕を見て約 3 倍を確保する(足りなければ通常の確保に回る)
	pool_.prepare (static_cast<size_t> (g_.fftWorld) * kPoolBytesPerBin);

	// 入力の履歴: 最古の参照(合成するフレームの中心 - worldHalf)まで届く長さ
	const int inNeed = g_.latency + g_.worldHalf + 4 * g_.hop + 8192;
	const int inSize = nextPow2 (inNeed * 2);
	in_.assign (inSize, 0.0);
	pop_.assign (inSize, 0.0);
	low_.assign (inSize, 0.0);
	inMask_ = inSize - 1;

	// 1kHz ローパス: 4 次 Butterworth を 2 回(voicelab の sosfiltfilt と同じ振幅特性)
	const double q4[2] = {0.54119610014619712, 1.3065629648763766};
	for (int s = 0; s < 4; ++s)
		lowpassBiquad (1000.0, q4[s & 1], g_.fs, lpB_[s], lpA_[s]);

	highpassBiquad (kPopHz, 0.70710678118654752, g_.fs, hpB_, hpA_);

	// 高さの追跡
	trackStep_ = std::max (1, static_cast<int> (g_.fs / kTrackRate + 0.5));
	const double trackFs = static_cast<double> (g_.fs) / trackStep_;
	trackMin_ = static_cast<int> (trackFs / kF0Max);
	trackMax_ = static_cast<int> (trackFs / kF0Min) + 2;
	const int trackLen = 2 * (trackMax_ + static_cast<int> (std::max (kTrackWinPeriods * trackMax_, kTrackWinSec * trackFs)) + 4);
	trackX_.assign (trackLen, 0.0);
	trackSum_.assign (trackLen + 1, 0.0);
	trackPow_.assign (trackLen + 1, 0.0);
	trackCorr_.assign (trackMax_ + 2, 0.0);

	// YIN
	const int n = g_.yinFft;
	yinX_.assign (n, 0.0);
	yinR_.assign (n, 0.0);
	yinCorr_.assign (n, 0.0);
	yinCmnd_.assign (g_.tmax, 0.0);
	yinCs_.assign (g_.win + g_.tmax + 1, 0.0);
	yinXF_ = new fft_complex[n / 2 + 1];
	yinRF_ = new fft_complex[n / 2 + 1];
	yinPlanX_ = fft_plan_dft_r2c_1d (n, yinX_.data (), yinXF_, FFT_ESTIMATE);
	yinPlanR_ = fft_plan_dft_r2c_1d (n, yinR_.data (), yinRF_, FFT_ESTIMATE);
	yinPlanInv_ = fft_plan_dft_c2r_1d (n, yinXF_, yinCorr_.data (), FFT_ESTIMATE);
	yinPlans_ = true;

	// WORLD
	InitializeCheapTrickOption (g_.fs, &ctOpt_);
	InitializeD4COption (&d4cOpt_);
	// 有声 / 無声は高さの追跡で決める。D4C 自身の判定(LoveTrain)はきしみ声を雑音とみなし、
	// 声の途中が一瞬だけ雑音に化けるので使わない
	d4cOpt_.threshold = 0.0;
	ctFloor_ = GetF0FloorForCheapTrick (g_.fs, ctOpt_.fft_size);
	const int nb = g_.fftWorld / 2 + 1;
	local_.assign (2 * g_.worldHalf, 0.0);
	spTmp_.assign (nb, 0.0);
	apTmp_.assign (nb, 0.0);
	spSlot_.assign (kSynthSlots, std::vector<double> (nb, 0.0));
	apSlot_.assign (kSynthSlots, std::vector<double> (nb, 0.0));
	spRow_.resize (kSynthSlots);
	apRow_.resize (kSynthSlots);
	for (int i = 0; i < kSynthSlots; ++i)
	{
		spRow_[i] = spSlot_[i].data ();
		apRow_[i] = apSlot_[i].data ();
	}
	medScratch_.assign (kMedianHistory + 64, 0.0);

	const int outSize = nextPow2 ((g_.latency + 16384) * 2);
	wet_.assign (outSize, 0.0);
	dry_.assign (outSize, 0.0);
	outMask_ = outSize - 1;

	reset ();
}

void VoiceEngine::reset ()
{
	std::fill (in_.begin (), in_.end (), 0.0);
	std::fill (pop_.begin (), pop_.end (), 0.0);
	std::fill (low_.begin (), low_.end (), 0.0);
	std::memset (hp_, 0, sizeof (hp_));
	std::memset (lp_, 0, sizeof (lp_));
	nIn_ = 0;
	nextFrame_ = 0;
	for (int i = 0; i < kFrames; ++i)
	{
		aper_[i] = 1.0;
		naive_[i] = eF_[i] = lrF_[i] = pow_[i] = trackRaw_[i] = 0.0;
		f0Fix_[i] = f0Ext_[i] = foFinal_[i] = 0.0;
	}
	powSum_ = 0.0;
	audible_ = false;
	for (int i = 0; i < kFrames; ++i)
		for (int q = 0; q < kTrackCand; ++q)
		{
			trackCost_[i][q] = q == 0 ? 0.0 : kTrackNone;
			trackLogF0_[i][q] = 0.0;
			trackBack_[i][q] = 0;
		}

	if (synthInit_)
		DestroySynthesizer (&synth_);
	std::memset (&synth_, 0, sizeof (synth_));
	InitializeSynthesizer (g_.fs, 1000.0 * g_.hop / g_.fs, g_.fftWorld, 64, kSynthSlots, &synth_);
	synthInit_ = true;
	framesAdded_ = 0;
	synthWritten_ = 0;

	std::fill (wet_.begin (), wet_.end (), 0.0);
	std::fill (dry_.begin (), dry_.end (), 0.0);
	outRead_ = 0;
	mixCur_ = p_.bypass ? 0.0 : p_.mix;
	last_ = FrameInfo ();
	underruns_ = 0;
	rng_ = 0x12345678u;
}

double VoiceEngine::gauss ()
{
	auto u = [this] () {
		rng_ ^= rng_ << 13;
		rng_ ^= rng_ >> 17;
		rng_ ^= rng_ << 5;
		return (rng_ + 0.5) / 4294967296.0;
	};
	const double a = u (), b = u ();
	return std::sqrt (-2.0 * std::log (a)) * std::cos (2.0 * kPi * b);
}

//------------------------------------------------------------------------------
// 入出力
//------------------------------------------------------------------------------
double VoiceEngine::inAt (int64_t s) const
{
	return s < 0 ? 0.0 : in_[static_cast<size_t> (s & inMask_)];
}

double VoiceEngine::popAt (int64_t s) const
{
	return s < 0 ? 0.0 : pop_[static_cast<size_t> (s & inMask_)];
}

double VoiceEngine::lowAt (int64_t s) const
{
	return s < 0 ? 0.0 : low_[static_cast<size_t> (s & inMask_)];
}

void VoiceEngine::pushInput (double x)
{
	const double p = hpB_[0] * x + hp_[0];
	hp_[0] = hpB_[1] * x - hpA_[0] * p + hp_[1];
	hp_[1] = hpB_[2] * x - hpA_[1] * p;
	double y = p;
	for (int s = 0; s < 4; ++s)
	{
		const double o = lpB_[s][0] * y + lp_[s][0];
		lp_[s][0] = lpB_[s][1] * y - lpA_[s][0] * o + lp_[s][1];
		lp_[s][1] = lpB_[s][2] * y - lpA_[s][1] * o;
		y = o;
	}
	in_[static_cast<size_t> (nIn_ & inMask_)] = x;
	pop_[static_cast<size_t> (nIn_ & inMask_)] = p;
	low_[static_cast<size_t> (nIn_ & inMask_)] = y;
	dry_[static_cast<size_t> ((nIn_ + latency_) & outMask_)] = x;
	++nIn_;

	// 解析できるフレームをすべて進める
	const int64_t need = g_.win / 2 + g_.tmax; // フレーム中心から、解析に要る最後のサンプルまで
	while (static_cast<int64_t> (nextFrame_) * g_.hop + need <= nIn_ - 1)
	{
		const int64_t k = nextFrame_++;
		analyzeNewest (k);
		trackCandidates (k);
		if (k - kTrackLag >= 0) finalizeTrack (k);
		if (k - kExtSettle >= 0)
		{
			finalizeExtension (k - kExtSettle);
			bridgeGap (k - kExtSettle);
		}
		if (k - kDelayFrames >= 0) finalizeFrame (k - kDelayFrames);
	}
}

void VoiceEngine::process (const float* in, float* out, int n)
{
	for (int i = 0; i < n; ++i)
		pushInput (static_cast<double> (in[i]));

	const double target = p_.bypass ? 0.0 : std::min (1.0, std::max (0.0, p_.mix));
	const double coef = 1.0 - std::exp (-1.0 / (0.01 * g_.fs));
	for (int i = 0; i < n; ++i)
	{
		const int64_t r = outRead_++;
		if (r >= latency_ && r >= synthWritten_ + latency_)
			++underruns_; // 合成が間に合っていない(起きないはず)
		const size_t idx = static_cast<size_t> (r & outMask_);
		mixCur_ += (target - mixCur_) * coef;
		const double w = wet_[idx], d = dry_[idx];
		wet_[idx] = 0.0;
		out[i] = static_cast<float> (w * mixCur_ + d * (1.0 - mixCur_));
	}
}

//------------------------------------------------------------------------------
// 解析(1 フレーム)
//------------------------------------------------------------------------------
void VoiceEngine::analyzeNewest (int64_t k)
{
	const int W = g_.win, tmax = g_.tmax, tmin = g_.tmin, n = g_.yinFft;
	const int64_t c = k * g_.hop;
	const int64_t s0 = c - W / 2;
	const int len = W + tmax;

	// YIN: d(t) = e0 + et - 2 corr(t)、corr は FFT で
	std::fill (yinX_.begin (), yinX_.end (), 0.0);
	std::fill (yinR_.begin (), yinR_.end (), 0.0);
	double e0 = 0.0;
	yinCs_[0] = 0.0;
	for (int j = 0; j < len; ++j)
	{
		const double v = inAt (s0 + j);
		yinX_[j] = v;
		yinCs_[j + 1] = yinCs_[j] + v * v;
	}
	for (int j = 0; j < W; ++j)
	{
		yinR_[W - 1 - j] = yinX_[j];
		e0 += yinX_[j] * yinX_[j];
	}
	fft_execute (yinPlanX_);
	fft_execute (yinPlanR_);
	for (int b = 0; b <= n / 2; ++b)
	{
		const double xr = yinXF_[b][0], xi = yinXF_[b][1];
		const double rr = yinRF_[b][0], ri = yinRF_[b][1];
		yinXF_[b][0] = xr * rr - xi * ri;
		yinXF_[b][1] = xr * ri + xi * rr;
	}
	fft_execute (yinPlanInv_);
	double* cm = yinCmnd_.data ();
	cm[0] = 1.0;
	double cum = 0.0;
	for (int t = 1; t < tmax; ++t)
	{
		const double corr = yinCorr_[W - 1 + t] / n;
		const double et = yinCs_[t + W] - yinCs_[t];
		const double d = e0 + et - 2.0 * corr;
		cum += d;
		cm[t] = d * t / std::max (cum, 1e-12);
	}

	// 局所的な谷(t は [tmin + 1, tmax - 3])
	int best = -1, first = -1;
	double bestV = 1e9;
	for (int t = tmin + 1; t <= tmax - 3; ++t)
	{
		if (cm[t] < cm[t - 1] && cm[t] <= cm[t + 1])
		{
			if (cm[t] < bestV)
			{
				bestV = cm[t];
				best = t;
			}
			if (first < 0 && cm[t] < kYinClear)
				first = t;
		}
	}
	if (best < 0)
	{
		for (int t = tmin; t < tmax - 1; ++t)
			if (cm[t] < bestV)
			{
				bestV = cm[t];
				best = t;
			}
	}
	const int tYin = first >= 0 ? first : best;
	const int i = fr (k);
	aper_[i] = bestV;
	naive_[i] = g_.fs / parab (cm, tmax, tYin);

	// 延長の判定用(フレームの位置から 2 ホップ分)
	double e2 = 0.0, l2 = 0.0;
	for (int j = 0; j < 2 * g_.hop; ++j)
	{
		const double v = popAt (c + j), l = lowAt (c + j);
		e2 += v * v;
		l2 += l * l;
	}
	eF_[i] = std::sqrt (e2 / (2 * g_.hop));
	lrF_[i] = (l2 / (2 * g_.hop)) / (e2 / (2 * g_.hop) + 1e-20);

	// 音量の基準: 過去 3 秒の RMS
	const double pw = e0 / W;
	powSum_ += pw - (k >= kMedianHistory ? pow_[fr (k - kMedianHistory)] : 0.0);
	pow_[i] = pw;
	const double ref = std::sqrt (std::max (0.0, powSum_) / static_cast<double> (std::min<int64_t> (k + 1, kMedianHistory)));
	audible_ = std::sqrt (pw) > ref * kEnergyRef && pw > 1e-12;
}

// 高さの候補を出して、そこまでの道のりの不利を計算する。
// 短い窓(周期の 1.2 倍、中心はフレームの位置)で測るので、きしみ声や高さが速く動く所でも周期が見える。
// 代わりに 1 フレームだけでは倍・半分の周期と区別しにくいので、前後とのつながりで選ぶ(動的計画法)
void VoiceEngine::trackCandidates (int64_t k)
{
	const int ii = fr (k);
	const double trackFs = static_cast<double> (g_.fs) / trackStep_;
	const int len = static_cast<int> (trackX_.size ()), mid = len / 2;
	const int64_t c = k * g_.hop;
	for (int j = 0; j < len; ++j)
	{
		const double v = lowAt (c + static_cast<int64_t> (j - mid) * trackStep_);
		trackX_[j] = v;
		trackSum_[j + 1] = trackSum_[j] + v;
		trackPow_[j + 1] = trackPow_[j] + v * v;
	}
	const double* x = trackX_.data ();
	for (int t = trackMin_ - 1; t <= trackMax_; ++t)
	{
		const int w = static_cast<int> (std::max (kTrackWinPeriods * t, kTrackWinSec * trackFs));
		const int a = mid - (t + w) / 2, b = a + t;
		const double sa = trackSum_[a + w] - trackSum_[a], sb = trackSum_[b + w] - trackSum_[b];
		const double ea = trackPow_[a + w] - trackPow_[a] - sa * sa / w;
		const double eb = trackPow_[b + w] - trackPow_[b] - sb * sb / w;
		double dot = 0.0;
		for (int j = 0; j < w; ++j)
			dot += x[a + j] * x[b + j];
		trackCorr_[t] = (dot - sa * sb / w) / std::sqrt (std::max (ea, 0.0) * std::max (eb, 0.0) + 1e-12);
	}

	// 山を、周期の長さの不利を引いた高さの順に残す
	double local[kTrackCand];
	std::fill (local, local + kTrackCand, kTrackNone);
	double* lf = trackLogF0_[ii];
	std::fill (lf, lf + kTrackCand, 0.0);
	for (int t = trackMin_; audible_ && t < trackMax_; ++t) // 小さすぎる音には候補を出さない(無声)
	{
		const double r = trackCorr_[t];
		if (!(r > trackCorr_[t - 1] && r >= trackCorr_[t + 1] && r > kTrackMinCorr))
			continue;
		const double cost = 1.0 - r + kTrackOctCost * std::log2 (t * 600.0 / trackFs);
		int q = kTrackCand - 1;
		if (cost >= local[q])
			continue;
		for (; q > 1 && cost < local[q - 1]; --q)
		{
			local[q] = local[q - 1];
			lf[q] = lf[q - 1];
		}
		local[q] = cost;
		lf[q] = std::log2 (trackFs / parab (trackCorr_.data (), trackMax_ + 1, t));
	}
	const double refF0 = referenceF0 (k - kExtSettle - 1);
	if (refF0 > 0.0)
	{
		const double floorLog = std::log2 (kTrackRefRatio * refF0), ceilLog = std::log2 (kTrackHighRatio * refF0);
		for (int q = 1; q < kTrackCand && local[q] < kTrackNone; ++q)
			local[q] += kTrackRefCost * (std::max (0.0, floorLog - lf[q]) + std::max (0.0, lf[q] - ceilLog));
	}
	// 無声: 低域主体の音が鳴っているあいだは選びにくくする
	double pk = 0.0;
	for (int64_t m = std::max<int64_t> (0, k - 40); m <= k; ++m)
		pk = std::max (pk, eF_[fr (m)]);
	const bool loud = eF_[ii] > kExtendEnergy * pk && eF_[ii] > kTrackSilence && lrF_[ii] > kExtendLowRatio;
	local[0] = loud ? kTrackUnvoicedLoud : kTrackUnvoiced;

	const double* prevCost = k > 0 ? trackCost_[fr (k - 1)] : nullptr;
	const double* prevLog = k > 0 ? trackLogF0_[fr (k - 1)] : nullptr;
	double* cost = trackCost_[ii];
	double lowest = kTrackNone;
	for (int q = 0; q < kTrackCand; ++q)
	{
		cost[q] = local[q];
		trackBack_[ii][q] = 0;
		if (local[q] >= kTrackNone)
			continue;
		if (prevCost)
		{
			double best = 2.0 * kTrackNone;
			for (int m = 0; m < kTrackCand; ++m)
			{
				if (prevCost[m] >= kTrackNone)
					continue;
				double move = 0.0;
				if ((m == 0) != (q == 0))
					move = kTrackSwitchCost;
				else if (q != 0)
					move = kTrackMoveCost * std::min (std::fabs (lf[q] - prevLog[m]), kTrackMoveMax);
				if (prevCost[m] + move < best)
				{
					best = prevCost[m] + move;
					trackBack_[ii][q] = static_cast<int8_t> (m);
				}
			}
			cost[q] += best;
		}
		lowest = std::min (lowest, cost[q]);
	}
	for (int q = 0; q < kTrackCand; ++q)
		if (cost[q] < kTrackNone)
			cost[q] -= lowest;
}

// いちばん不利の少ない道を kTrackLag フレームさかのぼって、そこの高さを決める
void VoiceEngine::finalizeTrack (int64_t k)
{
	const double* cost = trackCost_[fr (k)];
	int q = static_cast<int> (std::min_element (cost, cost + kTrackCand) - cost);
	const int64_t i = k - kTrackLag;
	size_t n = 0;
	for (int64_t m = k; m > i; --m)
	{
		if (q > 0)
			medScratch_[n++] = trackLogF0_[fr (m)][q];
		q = trackBack_[fr (m)][q];
	}
	const int ii = fr (i);
	double f = q > 0 ? std::pow (2.0, trackLogF0_[ii][q]) : 0.0;
	if (f > 0.0)
	{
		trackRaw_[ii] = trackLogF0_[ii][q];
		medScratch_[n++] = trackRaw_[ii];
		int gap = 0;
		for (int64_t m = i - 1; m >= 0 && m >= i - kOutlierBack && gap <= kOutlierGap; --m) // 同じ有声区間の中だけ
		{
			if (f0Fix_[fr (m)] > 0.0)
			{
				medScratch_[n++] = trackRaw_[fr (m)];
				gap = 0;
			}
			else
				++gap;
		}
		const double med = medianOf (medScratch_, n);
		if (std::fabs (trackRaw_[ii] - med) > kOutlierOct)
			f = std::pow (2.0, med);
	}
	if (f > 0.0 && aper_[ii] < kYinClear && std::fabs (naive_[ii] / f - 1.0) < kYinAgree)
		f = naive_[ii];
	f0Fix_[ii] = f;
}

// 低い声ではパルスの間隔が eF_ の窓(10ms)より長く、パルスのあいだが無音に見える。
// 周期の 1.5 倍が窓に入るように、前後に何フレーム見るか(高い声では 0)
int VoiceEngine::pulseReach (double f0)
{
	const double extra = 1.5 / std::max (f0, kF0Min) - 2.0 * kHopSec;
	return std::min (kPulseReachMax, std::max (0, static_cast<int> (std::ceil (extra / kHopSec / 2.0))));
}

// フレーム i で、peak に比べて十分な大きさの低域主体の音が鳴っているか
bool VoiceEngine::soundsVoiced (int64_t i, int reach, double peak) const
{
	double top = 0.0, e = 0.0, l = 0.0;
	for (int64_t m = std::max<int64_t> (0, i - reach); m <= i + reach; ++m)
	{
		const double v = eF_[fr (m)];
		top = std::max (top, v);
		e += v * v;
		l += v * v * lrF_[fr (m)];
	}
	return top > kExtendEnergy * peak && l > kExtendLowRatio * e;
}

// i(無声)が、直前の有声区間の終わりから後ろに延ばされるか。延ばされるなら tail に F0
bool VoiceEngine::forwardFilled (int64_t i, double* tail) const
{
	// 直前の有声フレーム b - 1 を探す(i - b < kOffsetExtend)
	int64_t b = -1;
	for (int64_t m = i - 1; m >= 0 && i - m <= kOffsetExtend; --m)
		if (f0Fix_[fr (m)] > 0.0)
		{
			b = m + 1;
			break;
		}
	if (b < 0)
		return false;
	// 区間の頭とピーク(最大 400 フレーム遡る)
	int64_t a = b - 1;
	double pk = 0.0;
	while (a >= 0 && b - a <= 400 && f0Fix_[fr (a)] > 0.0)
	{
		pk = std::max (pk, eF_[fr (a)]);
		--a;
	}
	++a;
	const int reach = pulseReach (f0Fix_[fr (b - 1)]);
	for (int64_t m = b; m <= i; ++m)
		if (f0Fix_[fr (m)] != 0.0 || !soundsVoiced (m, reach, pk))
			return false;
	if (tail)
	{
		double v[kHeadFrames];
		size_t n = 0;
		for (int64_t m = std::max (a, b - kHeadFrames); m < b; ++m)
			v[n++] = f0Fix_[fr (m)];
		*tail = medianArr (v, n);
	}
	return true;
}

// 有声区間の頭と終わりを、低域主体の音が鳴っている範囲まで延ばす
void VoiceEngine::finalizeExtension (int64_t i)
{
	const int ii = fr (i);
	if (f0Fix_[ii] > 0.0)
	{
		f0Ext_[ii] = f0Fix_[ii];
		return;
	}
	double tail = 0.0;
	if (forwardFilled (i, &tail))
	{
		f0Ext_[ii] = tail;
		return;
	}
	// 次の有声区間の頭 a(a - i <= kOnsetExtend)
	int64_t a = -1;
	for (int64_t m = i + 1; m <= i + kOnsetExtend; ++m)
		if (f0Fix_[fr (m)] > 0.0)
		{
			a = m;
			break;
		}
	if (a < 0)
	{
		f0Ext_[ii] = 0.0;
		return;
	}
	// 区間のピーク(確定している範囲 = i + 2 * kHeadFrames まで)と、頭の F0
	double pk = 0.0;
	double head[kHeadFrames];
	size_t nh = 0;
	for (int64_t m = a; m <= i + 2 * kHeadFrames && f0Fix_[fr (m)] > 0.0; ++m)
	{
		pk = std::max (pk, eF_[fr (m)]);
		if (m < a + kHeadFrames)
			head[nh++] = f0Fix_[fr (m)];
	}
	const int reach = pulseReach (f0Fix_[fr (a)]);
	for (int64_t m = i; m < a; ++m)
	{
		if (forwardFilled (m, nullptr) || !soundsVoiced (m, reach, pk))
		{
			f0Ext_[ii] = 0.0;
			return;
		}
	}
	f0Ext_[ii] = medianArr (head, nh);
}

// 有声区間のあいだの短い切れ目をつなぐ。i は f0Ext_ が決まったばかりのフレーム。
// きしみ声ではパルスの間隔が不ぞろいで、周期性が途切れて有声 / 無声が細かく入れ替わるため。
// 確定(finalizeFrame)で使うのは i から 10 フレーム以上前なので、ここで過去のフレームを書き換えてよい
void VoiceEngine::bridgeGap (int64_t i)
{
	if (f0Ext_[fr (i)] <= 0.0 || i < 1)
		return;
	// 周期が測れたフレーム(f0Fix_)どうしの間。延ばした部分もまとめて直線(対数)で結び、段差をなくす
	if (f0Fix_[fr (i)] > 0.0 && f0Fix_[fr (i - 1)] <= 0.0)
	{
		int64_t b = i - 1;
		while (b >= 0 && i - b <= kBridgeSearch && f0Fix_[fr (b)] <= 0.0)
			--b;
		if (b >= 0 && f0Fix_[fr (b)] > 0.0)
		{
			double pk = 0.0;
			for (int64_t m = b; m >= 0 && b - m < kBridgeSearch && f0Fix_[fr (m)] > 0.0; --m)
				pk = std::max (pk, eF_[fr (m)]);
			int hole = 0, oldHole = 0; // oldHole: 書き換えられる範囲より前の穴
			const int reach = pulseReach (std::min (f0Fix_[fr (b)], f0Fix_[fr (i)]));
			bool sounding = true;
			for (int64_t m = b + 1; m < i; ++m)
			{
				const int mm = fr (m);
				if (f0Ext_[mm] <= 0.0)
					++(m < i - kBridgeRamp ? oldHole : hole);
				sounding = sounding && soundsVoiced (m, reach, pk);
			}
			// 子音や息継ぎはつながない: 音が続いていて低域主体のときか、切れ目が 2 フレーム以下のときだけ
			if (oldHole == 0 && (hole <= 2 || sounding))
			{
				b = std::max (b, i - kBridgeRamp - 1);
				const double lb = std::log2 (f0Ext_[fr (b)]), li = std::log2 (f0Ext_[fr (i)]);
				for (int64_t m = b + 1; m < i; ++m)
					f0Ext_[fr (m)] = std::pow (2.0, lb + (li - lb) * static_cast<double> (m - b) / static_cast<double> (i - b));
				return;
			}
		}
	}
	// 延ばした部分どうしのあいだに残った 1〜2 フレームの穴
	if (f0Ext_[fr (i - 1)] <= 0.0)
		for (int64_t b = i - 2; b >= 0 && b >= i - 3; --b)
			if (f0Ext_[fr (b)] > 0.0)
			{
				const double lb = std::log2 (f0Ext_[fr (b)]), li = std::log2 (f0Ext_[fr (i)]);
				for (int64_t m = b + 1; m < i; ++m)
					f0Ext_[fr (m)] = std::pow (2.0, lb + (li - lb) * static_cast<double> (m - b) / static_cast<double> (i - b));
				return;
			}
}

// 基準 F0: newest までの 3 秒の有声フレームの中央値(無ければ 0)
double VoiceEngine::referenceF0 (int64_t newest)
{
	size_t n = 0;
	for (int64_t m = std::max<int64_t> (0, newest - kMedianHistory + 1); m <= newest; ++m)
	{
		const double f = f0Ext_[fr (m)];
		if (f > 0.0)
			medScratch_[n++] = f;
	}
	return medianOf (medScratch_, n);
}

//------------------------------------------------------------------------------
// 確定(変換後の F0 を決めて合成へ)
//------------------------------------------------------------------------------
void VoiceEngine::finalizeFrame (int64_t j)
{
	const double r = std::pow (2.0, p_.pitchSt / 12.0);
	const double lr0 = std::log2 (r);
	const int64_t lo = j - 6, hi = j + kHpfAhead + kRatioSmooth / 2 + kOutSmooth / 2 - 1; // j - 6 .. j + 15

	// 基準 F0: 過去 3 秒(〜確定している先頭)の有声フレームの中央値
	const double med = referenceF0 (hi);

	constexpr int kSpan = 32;
	double lr[kSpan], lrs[kSpan], lfo[kSpan], fo[kSpan];
	bool v[kSpan];
	auto at = [lo] (int64_t m) { return static_cast<int> (m - lo); };
	for (int64_t m = lo; m <= hi; ++m)
	{
		const double f = m >= 0 ? f0Ext_[fr (m)] : 0.0;
		const int q = at (m);
		v[q] = f > 0.0;
		if (v[q])
		{
			double fin = f;
			if (med > 0.0 && f < med)
				fin = med * std::pow (f / med, p_.lowCompress);
			lr[q] = std::log2 (fin / f) + lr0;
		}
		else
			lr[q] = lr0;
	}
	// ピッチ比をならす(5 フレーム: m-2..m+2)
	for (int64_t m = lo + 2; m <= hi - 2; ++m)
	{
		const int q = at (m);
		if (!v[q])
		{
			lrs[q] = lr0;
			continue;
		}
		double num = 0.0, den = 0.0;
		for (int d = -2; d <= 2; ++d)
			if (v[q + d])
			{
				num += lr[q + d];
				den += 1.0;
			}
		lrs[q] = num / den;
	}
	for (int64_t m = lo + 2; m <= hi - 2; ++m)
	{
		const int q = at (m);
		lfo[q] = v[q] ? std::log2 (f0Ext_[fr (m)]) + lrs[q] : 0.0;
	}
	// 出力 F0 をならす(8 フレーム: m-4..m+3)
	for (int64_t m = j; m <= j + kHpfAhead; ++m)
	{
		const int q = at (m);
		if (!v[q])
		{
			fo[q] = 0.0;
			continue;
		}
		double num = 0.0, den = 0.0;
		for (int d = -4; d <= 3; ++d)
			if (v[q + d])
			{
				num += lfo[q + d];
				den += 1.0;
			}
		fo[q] = std::pow (2.0, num / den);
	}
	const double foJ = fo[at (j)];
	foFinal_[fr (j)] = foJ;

	// HPF 用: 前 50ms の確定値と、先 50ms の見込み
	double hpfF0 = 0.0;
	for (int64_t m = std::max<int64_t> (0, j - kHpfHold); m < j; ++m)
		hpfF0 = std::max (hpfF0, foFinal_[fr (m)]);
	for (int64_t m = j; m <= j + kHpfAhead; ++m)
		hpfF0 = std::max (hpfF0, fo[at (m)]);

	const double f0In = f0Ext_[fr (j)];
	last_.inF0 = f0In;
	last_.outF0 = foJ;
	synthesizeFrame (j, f0In, foJ, hpfF0);
}

void VoiceEngine::synthesizeFrame (int64_t j, double f0In, double f0Out, double hpfF0)
{
	RtPool::Scope rt (pool_); // ここから先の WORLD の new[] は、先に確保した場所を使う
	const int L = g_.worldHalf;
	const int64_t c = j * g_.hop;
	for (int q = 0; q < 2 * L; ++q)
		local_[q] = inAt (c - L + q);
	const double tpos = static_cast<double> (L) / g_.fs;
	// 包絡の分析に渡す F0。CheapTrick の下限(約 71Hz)より低いと無声扱いの短い窓になり、
	// きしみ声ではフレームごとに包絡の大きさが揺れて、出力に低い周期が乗る。下限まで持ち上げる
	double f0a = f0In > 0.0 ? std::max (f0In, ctFloor_ * 1.02) : 0.0;
	double* spRow = spTmp_.data ();
	double* apRow = apTmp_.data ();
	CheapTrick (local_.data (), 2 * L, g_.fs, &tpos, &f0a, 1, &ctOpt_, &spRow);
	D4C (local_.data (), 2 * L, g_.fs, &tpos, &f0a, 1, g_.fftWorld, &d4cOpt_, &apRow);

	const int nbins = g_.fftWorld / 2 + 1;
	const int slot = static_cast<int> (framesAdded_ % kSynthSlots);
	double* sp = spRow_[slot];
	double* ap = apRow_[slot];
	const int nb = nbins;
	const double alpha = (f0In > 0.0) ? p_.formant : 1.0;
	const double df = static_cast<double> (g_.fs) / g_.fftWorld;

	const double g1 = std::pow (10.0, p_.h1Db / 20.0), g2 = std::pow (10.0, p_.h2Db / 20.0);
	const double gs = std::pow (10.0, p_.lowShelfDb / 20.0), gh = std::pow (10.0, p_.highShelfDb / 20.0);
	const double bl2 = std::pow (10.0, p_.breathDb / 10.0);
	const double fc = hpfF0 > 0.0 ? hpfF0 * p_.hpfRatio : kHpfUnvoicedHz;
	const double ls4 = std::pow (kLowShelfHz, 4.0), hs4 = std::pow (kHighShelfHz, 4.0);
	const double bw = 0.35 * f0Out;
	// 揺れ: WORLD は規則正しいパルスで作り直すので、元の声にあった周期ごとの細かな揺れが消えて細く聞こえる。
	// フレーム(5ms)ごとに F0 と音量へ小さな乱数を足して戻す
	double shim = 1.0;
	if (f0Out > 0.0)
	{
		if (p_.jitterPct > 0.0)
			f0Out *= std::max (0.5, 1.0 + 0.01 * p_.jitterPct * gauss ());
		if (p_.shimmerDb > 0.0)
			shim = std::pow (10.0, p_.shimmerDb * gauss () / 20.0);
	}

	for (int b = 0; b < nb; ++b)
	{
		// フォルマント: new(b) = old(b / alpha)(右端は端の値)
		const double src = b / alpha;
		double s, a;
		if (src >= nb - 1)
		{
			s = spTmp_[nb - 1];
			a = apTmp_[nb - 1];
		}
		else
		{
			const int i0 = static_cast<int> (src);
			const double t = src - i0;
			s = spTmp_[i0] * (1.0 - t) + spTmp_[i0 + 1] * t;
			a = apTmp_[i0] * (1.0 - t) + apTmp_[i0 + 1] * t;
		}
		const double f = std::max (b * df, 1e-3);
		const double f4 = f * f * f * f;
		double amp = (gs + (1.0 - gs) * f4 / (f4 + ls4)) * (1.0 + (gh - 1.0) * f4 / (f4 + hs4));
		if (f0Out > 0.0)
		{
			const double u1 = (f - f0Out) / bw, u2 = (f - 2.0 * f0Out) / bw;
			amp *= 1.0 + (g1 - 1.0) * std::exp (-0.5 * u1 * u1) + (g2 - 1.0) * std::exp (-0.5 * u2 * u2);
		}
		amp /= std::sqrt (1.0 + std::pow (fc / f, 8.0));
		sp[b] = std::max (s * amp * amp * shim * shim, 1e-16);

		// 息: 2kHz より上の非周期成分の割合(パワー)を足す
		double a2 = a * a;
		if (f0Out > 0.0)
		{
			const double hp = 1.0 / (1.0 + std::pow (p_.breathHz / f, 4.0));
			a2 = a2 + (1.0 - a2) * bl2 * hp * hp;
		}
		ap[b] = std::sqrt (std::min (1.0, std::max (a2, 1e-12)));
	}
	f0Slot_[slot] = f0Out;
#ifdef VC_DEBUG_DUMP
	if (FILE* dbg = std::fopen ("vc_dump.bin", j == 0 ? "wb" : "ab"))
	{
		const double hdr[3] = {f0In, f0Out, static_cast<double> (nb)};
		std::fwrite (hdr, sizeof (double), 3, dbg);
		std::fwrite (sp, sizeof (double), nb, dbg);
		std::fwrite (ap, sizeof (double), nb, dbg);
		std::fclose (dbg);
	}
#endif

	if (AddParameters (&f0Slot_[slot], 1, &spRow_[slot], &apRow_[slot], &synth_) == 1)
		++framesAdded_;
	while (Synthesis2 (&synth_) != 0)
	{
		const int bs = synth_.buffer_size;
		for (int q = 0; q < bs; ++q)
		{
			const int64_t pos = synthWritten_ + q + latency_;
			if (pos >= outRead_)
				wet_[static_cast<size_t> (pos & outMask_)] = synth_.buffer[q];
		}
		synthWritten_ += bs;
	}
	if (IsLocked (&synth_) == 1)
		RefreshSynthesizer (&synth_);
}

} // namespace VoiceChanger
