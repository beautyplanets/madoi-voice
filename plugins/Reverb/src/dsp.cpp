// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include <algorithm>
#include <cmath>

namespace Reverb {

namespace {
constexpr double kPi = 3.14159265358979323846;
constexpr double kSound = 343.0; // 音速 m/s
// 残響のループ(部屋の大きさ 1500m³ のときの長さ ms)。互いに素に近い値にしてむらを減らす
constexpr double kLineMs[Dsp::kLines] = {29.7, 37.1, 41.1, 43.7, 53.3, 59.9, 67.1, 73.7};
constexpr double kDiffMs[2][Dsp::kDiffusers] = {{4.77, 3.59, 12.73, 9.31}, {5.13, 3.17, 11.89, 8.53}};
constexpr double kMinFdn = 0.3, kMaxFdn = 2.8;
constexpr double kMaxPreMs = 260.0;
constexpr double kMaxErMs = 220.0;
constexpr double kLfoDepthMs = 0.35;
constexpr double kInGain = 0.35;
constexpr double kFdnOut = 1.7;     // 大きさ 1500m³・残響 1.8 秒で、残響の出力が入力の約 -3dB
constexpr double kFdnPower = 0.5;   // そのときの残響の出力のエネルギー(入力 1 に対して)
constexpr double kRevScale = 0.0017; // 物理モデルの残響量への係数(既存製品の挙動を観察して、残響の量と初期反射の時間分布を近似した)
constexpr double kWallReflect = 0.75;
constexpr double kErScale = 0.9;   // 初期反射の強さの係数(同上)
constexpr double kInjOut = 1.0;   // 拡散後の音を残響の出力に直接足す量
constexpr double kLfShift = 0.5;
constexpr double kHfShift = 1.4;
constexpr double kFadeMs = 40.0;
// 立ち上がりの重み(二乗和が 1)
constexpr double kOnset[3] = {0.2182178902359924, 0.4364357804719848, 0.8728715609439696};

// FDN の出力のエネルギーの目安(ループ 1 周のゲイン g の 1/(1 − g²) の平均)。
// ループが短いほど・残響が長いほど大きくなるので、これで割って一定にする
double fdnPower (double scale, double rt)
{
	double sum = 0.0;
	for (double ms : kLineMs)
	{
		const double g = std::pow (10.0, -3.0 * ms * 0.001 * scale / std::max (0.05, rt));
		sum += 1.0 / std::max (1e-6, 1.0 - g * g);
	}
	return sum / Dsp::kLines;
}

double onePole (double hz, double sr)
{
	return 1.0 - std::exp (-2.0 * kPi * std::min (hz, sr * 0.45) / sr);
}

// 決まった並びの疑似乱数(0〜1)。同じ設定なら毎回同じ反射の形になる
double hash01 (int a, int b)
{
	unsigned x = static_cast<unsigned> (a * 73856093) ^ static_cast<unsigned> (b * 19349663) ^ 0x9E3779B9u;
	x ^= x >> 16;
	x *= 0x7feb352du;
	x ^= x >> 15;
	x *= 0x846ca68bu;
	x ^= x >> 16;
	return (x & 0xFFFFFF) / static_cast<double> (0x1000000);
}

double linkedPreDelayMs (double roomSize, double dimension)
{
	const double sideMs = std::cbrt (roomSize) / kSound * 1000.0;
	return sideMs * (1.72 + 0.33 * std::max (0.0, dimension - 3.0));
}
} // namespace

RoomModel RoomModel::build (const Params& p)
{
	RoomModel m;
	const double side = std::cbrt (std::max (1.0, p.roomSize));
	const double d = std::max (0.1, p.distance);
	const double dim = std::clamp (p.dimension, 1.0, 3.99);
	const double lastMs = 0.9 * linkedPreDelayMs (p.roomSize, dim);
	double erEnergy = 0.0;
	for (int ch = 0; ch < 2; ++ch)
	{
		for (int k = 0; k < kTaps; ++k)
		{
			const double r1 = hash01 (ch * 101 + 7, k), r2 = hash01 (ch * 211 + 3, k + 50);
			const double pos = (k + 0.5 + 0.4 * (r1 - 0.5)) / kTaps; // 0〜1(何番目の反射か)
			const double u = std::pow (pos, 1.0 / dim);
			// 時刻: 最後の反射(Link のプリディレイの 0.9 倍)までに、pos^(2/Dimension) で並べる
			// (Dimension 3 で最初の反射は約 10ms、後ろほど詰まる)
			m.tapMs[ch][k] = std::max (1.0, lastMs * std::pow (pos, 2.0 / dim));
			// 強さ: 壁で反射するたびに弱まり(後の反射ほど回数が多い)、距離が遠いほど強くなる。
			// 距離の効き方は後の反射ほど大きい(最初の反射は距離でほぼ変わらず、
			// 最後の反射は距離にほぼ比例)。d0 は部屋の一辺の 0.28 倍
			const double order = 1.0 + 4.0 * u;
			const double d0 = 0.28 * side;
			const double nearFar = std::pow (d / (d + d0), 0.3 + 1.2 * u);
			const double sign = hash01 (ch * 31 + 5, k + 90) < 0.5 ? -1.0 : 1.0;
			m.tapGain[ch][k] = sign * kErScale * std::pow (kWallReflect, order) * nearFar * (0.8 + 0.4 * r2);
			m.tapCross[ch][k] = (k % 3) == 1;
			erEnergy += m.tapGain[ch][k] * m.tapGain[ch][k];
		}
	}
	erEnergy *= 0.5; // チャンネルあたり

	const double rt = std::max (0.1, p.decay);
	const double rc = 0.057 * std::sqrt (p.roomSize / rt);
	const double revRef = p.link ? kRevScale * (d / rc) * (d / rc) : std::max (1e-4, erEnergy);
	const double f = std::pow (10.0, p.balance / 20.0);
	const double dry = 1.0 / f;          // 原音・反射のエネルギーの倍率
	const double rev = revRef * f;       // 残響のエネルギー
	const double total = dry * (1.0 + erEnergy) + rev;
	const double dryAmp = std::sqrt (dry / total);

	m.direct = dryAmp;
	for (auto& row : m.tapGain)
		for (double& g : row)
			g *= dryAmp;
	m.reverb = std::sqrt (rev / total / kFdnPower);
	m.preDelayMs = std::clamp (p.link ? linkedPreDelayMs (p.roomSize, dim) : p.preDelay, 10.0, 250.0);
	m.fdnScale = std::clamp (std::cbrt (p.roomSize / 1500.0), kMinFdn, kMaxFdn);

	// 画面: Link オン・Balance 0 で、残響の始まりが最後の反射と同じ高さ
	const double last = 0.5 * (std::fabs (m.tapGain[0][kTaps - 1]) + std::fabs (m.tapGain[1][kTaps - 1]));
	m.reverbStartDb = 20.0 * std::log10 (std::max (1e-6, last)) + 10.0 * std::log10 (rev / std::max (1e-9, revRef) * f);
	return m;
}

double decayAt (double hz, const Params& p)
{
	// 低域・高域の境目を中心に、なめらかに倍率が変わる(シェルフの形)
	const double lo = 1.0 / (1.0 + (hz / p.lfFreq) * (hz / p.lfFreq));
	const double hi = 1.0 / (1.0 + (p.hfFreq / hz) * (p.hfFreq / hz));
	const double ratio = 1.0 + (p.lfRatio - 1.0) * lo + (p.hfRatio - 1.0) * hi;
	return p.decay * std::max (0.05, ratio);
}

void Dsp::prepare (double sampleRate)
{
	sr_ = sampleRate > 0 ? sampleRate : 48000.0;
	const double ms = sr_ * 0.001;
	for (auto& d : erIn_)
		d.init (static_cast<int> (kMaxErMs * ms) + 4);
	for (auto& d : pre_)
		d.init (static_cast<int> (kMaxPreMs * ms) + 4);
	for (int c = 0; c < 2; ++c)
		for (int k = 0; k < kDiffusers; ++k)
		{
			diffLen_[c][k] = std::max (1, static_cast<int> (kDiffMs[c][k] * ms));
			diff_[c][k].init (diffLen_[c][k] + 1);
		}
	lfoDepth_ = kLfoDepthMs * ms;
	for (int i = 0; i < kLines; ++i)
	{
		baseLen_[i] = kLineMs[i] * ms;
		lines_[i].init (static_cast<int> (baseLen_[i] * kMaxFdn + 2.0 * lfoDepth_ * kMaxFdn) + 8);
		lfoPhase_[i] = i * 0.77;
		lfoInc_[i] = 2.0 * kPi * (0.13 + 0.071 * i) / sr_;
	}
	bypassStep_ = 1.0 / (0.010 * sr_);
	fadeStep_ = 1.0 / (kFadeMs * ms);
	bypassMix_ = target_.bypass ? 1.0 : 0.0;
	ducker_.prepare (sr_);
	lastErLowCut_ = -1.0;
	haveModel_ = false;
	reset ();
	startModel (target_);
	tapsCur_ = tapsNext_;
	fade_ = 1.0;
	directCur_ = directTarget_;
	reverbCur_ = reverbTarget_;
	preCur_ = preTarget_;
	fdnCur_ = fdnTarget_;
	updateBlock ();
}

void Dsp::reset ()
{
	for (auto& d : erIn_) d.clear ();
	for (auto& d : pre_) d.clear ();
	for (auto& row : diff_)
		for (auto& d : row) d.clear ();
	for (auto& d : lines_) d.clear ();
	for (int c = 0; c < 2; ++c)
	{
		shelfA_[c] = shelfB_[c] = revShelf_[c] = 0.0;
		erLowCut_[c].z1 = erLowCut_[c].z2 = 0.0;
	}
	for (int i = 0; i < kLines; ++i)
		lpLo_[i] = lpHi_[i] = 0.0;
}

// 部屋のモデルを作り直す(反射のタップは 40ms でクロスフェード)
void Dsp::startModel (const Params& p)
{
	const RoomModel m = RoomModel::build (p);
	const double ms = sr_ * 0.001;
	for (int ch = 0; ch < 2; ++ch)
		for (int k = 0; k < RoomModel::kTaps; ++k)
		{
			tapsNext_.delay[ch][k] =
			    std::clamp (static_cast<int> (m.tapMs[ch][k] * ms + 0.5), 1, static_cast<int> (erIn_[0].buf.size ()) - 2);
			tapsNext_.gain[ch][k] = static_cast<float> (m.tapGain[ch][k]);
			tapsNext_.cross[ch][k] = m.tapCross[ch][k];
		}
	directTarget_ = m.direct;
	reverbTarget_ = m.reverb;
	preTarget_ = m.preDelayMs * ms;
	fdnTarget_ = m.fdnScale;
	modelParams_ = p;
	haveModel_ = true;
	fade_ = 0.0;
}

void Dsp::updateBlock ()
{
	const Params& p = target_;
	// 部屋のモデル: 反射の切り替え中でなければ、変わったときに作り直す
	if (!haveModel_ || (fade_ >= 1.0 && !p.sameRoom (modelParams_)))
		startModel (p);

	// 残響のループのゲイン(中域)と、低域・高域のシェルフ(残響時間の倍率)
	const double rt = std::max (0.05, p.decay);
	for (int i = 0; i < kLines; ++i)
	{
		const double len = baseLen_[i] * fdnCur_ / sr_;
		gMid_[i] = std::pow (10.0, -3.0 * len / rt);
		const double gLo = std::pow (10.0, -3.0 * len / (rt * p.lfRatio));
		const double gHi = std::pow (10.0, -3.0 * len / (rt * p.hfRatio));
		kLo_[i] = gLo / gMid_[i] - 1.0;
		kHi_[i] = gHi / gMid_[i] - 1.0;
	}
	// 境目の周波数: 帯域ごとの残響時間が設定に近くなるよう、低域側は少し下、高域側は少し上に置く
	loCoef_ = onePole (p.lfFreq * kLfShift, sr_);
	hfCoef_ = onePole (p.hfFreq * kHfShift, sr_);
	diffCoef_ = 0.75 * std::clamp (p.density, 0.0, 1.0);

	// 音色: 反射の高域吸収(前半 / 後半で 2 倍)、残響の入口のシェルフ
	hiCoef_ = onePole (p.hiFreq, sr_);
	erGainA_ = std::pow (10.0, p.erAbsorb / 20.0);
	erGainB_ = std::pow (10.0, std::max (-24.0, 2.0 * p.erAbsorb) / 20.0);
	revShelfGain_ = std::pow (10.0, p.revShelf / 20.0);
	if (p.erLowCut != lastErLowCut_)
	{
		const double k = std::tan (kPi * std::min (p.erLowCut, sr_ * 0.45) / sr_);
		const double q = 0.70710678118654752440;
		const double n = 1.0 / (1.0 + k / q + k * k);
		for (auto& f : erLowCut_)
		{
			f.b0 = n;
			f.b1 = -2.0 * n;
			f.b2 = n;
			f.a1 = 2.0 * (k * k - 1.0) * n;
			f.a2 = (1.0 - k / q + k * k) * n;
		}
		lastErLowCut_ = p.erLowCut;
	}
	// 部屋の大きさ・残響時間によらず、残響の出力のエネルギーを一定に(量は RoomModel が決める)
	static const double kRefPower = fdnPower (1.0, 1.8);
	outGain_ = kFdnOut * std::sqrt (kRefPower / fdnPower (fdnCur_, rt));
}

template <typename T>
void Dsp::process (T* const* in, T* const* out, int numChannels, int numSamples)
{
	const Params& p = target_;
	const int nch = std::min (numChannels, 2);
	constexpr double kNorm = 0.35355339059327376220; // 1/√8
	const double kSlow = 1.0 - std::exp (-1.0 / (0.3 * sr_));
	const double kFast = 1.0 - std::exp (-1.0 / (0.02 * sr_));
	const double bypassT = p.bypass ? 1.0 : 0.0;
	const double partT[3] = {p.directOn ? std::pow (10.0, p.directGain / 20.0) : 0.0,
	                         p.earlyOn ? std::pow (10.0, p.earlyGain / 20.0) : 0.0,
	                         p.reverbOn ? std::pow (10.0, p.reverbGain / 20.0) : 0.0};
	const bool useLowCut = p.erLowCut > 17.0;

	updateBlock ();
	ducker_.setParams (p.duckAmount, p.duckSens, p.duckRelease);

	for (int s = 0; s < numSamples; ++s)
	{
		directCur_ += (directTarget_ - directCur_) * kFast;
		reverbCur_ += (reverbTarget_ - reverbCur_) * kFast;
		preCur_ += (preTarget_ - preCur_) * kFast;
		fdnCur_ += (fdnTarget_ - fdnCur_) * kSlow;
		for (int k = 0; k < 3; ++k)
			partCur_[k] += (partT[k] - partCur_[k]) * kFast;
		if (bypassMix_ != bypassT)
			bypassMix_ = bypassT > bypassMix_ ? std::min (bypassT, bypassMix_ + bypassStep_)
			                                  : std::max (bypassT, bypassMix_ - bypassStep_);

		double x[2];
		x[0] = static_cast<double> (in[0][s]);
		x[1] = nch > 1 ? static_cast<double> (in[1][s]) : x[0];
		erIn_[0].push (static_cast<float> (x[0]));
		erIn_[1].push (static_cast<float> (x[1]));

		// 初期反射(前半と後半に分け、後半は高域を 2 倍吸収)
		double er[2];
		for (int ch = 0; ch < 2; ++ch)
		{
			double a = 0.0, b = 0.0;
			for (int pass = 0; pass < 2; ++pass)
			{
				const Taps& t = pass == 0 ? tapsCur_ : tapsNext_;
				const double w = pass == 0 ? 1.0 - fade_ : fade_;
				if (w <= 0.0)
					continue;
				for (int k = 0; k < RoomModel::kTaps; ++k)
				{
					const Delay& src = erIn_[t.cross[ch][k] ? 1 - ch : ch];
					const double v = w * t.gain[ch][k] * src.readInt (t.delay[ch][k]);
					if (k < RoomModel::kTaps / 2) a += v;
					else b += v;
				}
			}
			shelfA_[ch] += (a - shelfA_[ch]) * hiCoef_;
			shelfB_[ch] += (b - shelfB_[ch]) * hiCoef_;
			double e = shelfA_[ch] + erGainA_ * (a - shelfA_[ch]) + shelfB_[ch] + erGainB_ * (b - shelfB_[ch]);
			if (useLowCut)
				e = erLowCut_[ch].run (e);
			er[ch] = e;
		}
		if (fade_ < 1.0)
		{
			fade_ = std::min (1.0, fade_ + fadeStep_);
			if (fade_ >= 1.0)
				tapsCur_ = tapsNext_;
		}

		// 残響: 入口の高域シェルフ → プリディレイ → 拡散 → FDN
		double inj[2];
		for (int c = 0; c < 2; ++c)
		{
			revShelf_[c] += (x[c] - revShelf_[c]) * hiCoef_;
			const double shaped = revShelf_[c] + revShelfGain_ * (x[c] - revShelf_[c]);
			pre_[c].push (static_cast<float> (shaped));
			// 残響の立ち上がりをなだらかに: プリディレイの手前 2 点(-2/3, -1/3)から少しずつ入れる
			const double ramp = std::min (20.0 * sr_ * 0.001, preCur_ * 0.5);
			double v = kOnset[0] * pre_[c].read (std::max (1.0, preCur_ - ramp * 2.0 / 3.0)) +
			           kOnset[1] * pre_[c].read (std::max (1.0, preCur_ - ramp / 3.0)) +
			           kOnset[2] * pre_[c].read (std::max (1.0, preCur_));
			for (int k = 0; k < kDiffusers; ++k)
			{
				const double d = diff_[c][k].readInt (diffLen_[c][k]);
				const double y = -diffCoef_ * v + d;
				diff_[c][k].push (static_cast<float> (v + diffCoef_ * y));
				v = y;
			}
			inj[c] = v * kInGain;
		}
		double z[kLines];
		for (int i = 0; i < kLines; ++i)
		{
			lfoPhase_[i] += lfoInc_[i];
			if (lfoPhase_[i] > 2.0 * kPi) lfoPhase_[i] -= 2.0 * kPi;
			const double dl = baseLen_[i] * fdnCur_ + lfoDepth_ * fdnCur_ * (1.0 + std::sin (lfoPhase_[i]));
			double y = lines_[i].read (std::max (1.0, dl));
			// 低域シェルフ → 高域シェルフ → 中域のゲイン(帯域ごとの残響時間)
			lpLo_[i] += (y - lpLo_[i]) * loCoef_;
			y += kLo_[i] * lpLo_[i];
			lpHi_[i] += (y - lpHi_[i]) * hfCoef_;
			y += kHi_[i] * (y - lpHi_[i]);
			z[i] = y * gMid_[i];
		}
		// 拡散後の音も少し直接出す(ループを 1 周するのを待たずに、プリディレイの時点から残響が始まるように)
		double revL = inj[0] * kInjOut, revR = inj[1] * kInjOut;
		for (int i = 0; i < kLines; ++i)
		{
			const double sgn = (i & 2) ? -1.0 : 1.0;
			if (i & 1) revR += z[i] * sgn;
			else revL += z[i] * sgn;
		}
		for (int h = 1; h < kLines; h <<= 1)
			for (int i = 0; i < kLines; i += h * 2)
				for (int j = i; j < i + h; ++j)
				{
					const double a = z[j], b = z[j + h];
					z[j] = a + b;
					z[j + h] = a - b;
				}
		for (int i = 0; i < kLines; ++i)
			lines_[i].push (static_cast<float> (z[i] * kNorm + inj[i & 1]));

		const double wet[2] = {revL * outGain_ * reverbCur_, revR * outGain_ * reverbCur_};
		// ダッキング: 乾いた声で歌っているかを見て、響き(初期反射と残響)だけを下げる。量 0% では 1 のまま
		const double duck = ducker_.tick (0.5 * (x[0] + x[1]));
		for (int c = 0; c < nch; ++c)
		{
			const double e = nch == 1 ? 0.5 * (er[0] + er[1]) : er[c];
			const double w = nch == 1 ? 0.5 * (wet[0] + wet[1]) : wet[c];
			double o = x[c] * directCur_ * partCur_[0] + duck * (e * partCur_[1] + w * partCur_[2]);
			o += (x[c] - o) * bypassMix_;
			out[c][s] = static_cast<T> (o);
		}
	}

	// 非正規化数を避ける
	for (int i = 0; i < kLines; ++i)
	{
		if (std::fabs (lpLo_[i]) < 1e-20) lpLo_[i] = 0.0;
		if (std::fabs (lpHi_[i]) < 1e-20) lpHi_[i] = 0.0;
	}
	for (int c = 0; c < 2; ++c)
	{
		for (double* v : {&shelfA_[c], &shelfB_[c], &revShelf_[c], &erLowCut_[c].z1, &erLowCut_[c].z2})
			if (std::fabs (*v) < 1e-20) *v = 0.0;
	}
}

template void Dsp::process<float> (float* const*, float* const*, int, int);
template void Dsp::process<double> (double* const*, double* const*, int, int);

} // namespace Reverb
