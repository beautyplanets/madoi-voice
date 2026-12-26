// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: Linkwitz-Riley 4 次のクロスオーバーで 3 帯域に分け、帯域ごとに圧縮する
// 参照元: S. H. Linkwitz, "Active Crossover Networks for Noncoincident Drivers", J. Audio Eng. Soc. 24(1), 1976(クロスオーバー)。圧縮は一般的な手法に基づく独自実装
#pragma once

#include "plugids.h"

namespace MultiComp {

struct BandParams
{
	double threshold = kSpecThreshold.def; // dB
	double ratio = kSpecRatio.def;
	double attackMs = kSpecAttack.def;
	double releaseMs = kSpecRelease.def;
	bool rms = false;
	double gain = 0.0; // dB
	bool active = true;
	bool solo = false;
};

struct Params
{
	double xoverLow = kSpecXoverLow.def;
	double xoverHigh = kSpecXoverHigh.def;
	double knee = kSpecKnee.def;
	double master = 0.0; // dB
	BandParams band[kBands];
	bool bypass = false;
};

// 入力レベル x(dB)に対する下げ幅(dB、正)。ソフトニー。画面と共用
double gainReduction (double x, double threshold, double ratio, double knee);
// 実際に使う境目(高い方は低い方の kMinXoverRatio 倍以上)
double effectiveXoverHigh (double low, double high);

//------------------------------------------------------------------------------
// 3 バンドコンプ(遅延なし)
//  帯域分割: x → LR4(f1) で 低 / 残り、残り → LR4(f2) で 中 / 高。
//            低には f2 のオールパスをかけて位相をそろえる(3 つ足すと振幅は平ら、位相だけ回る)
//  各帯域: L/R の大きい方で検出(Peak / RMS 約 10ms)、下げ幅は dB のまま アタック / リリース で追う
//------------------------------------------------------------------------------
class Dsp
{
public:
	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p);

	// reduction / level: 帯域ごとの、このブロックの下げ幅の最大(dB)と検出レベルの最大(dB)
	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, float reduction[kBands],
	              float level[kBands]);

private:
	// TPT SVF(Q = 0.707、バターワース)。lp / bp / hp を同時に出す
	struct Svf
	{
		double s1 = 0.0, s2 = 0.0;
		void run (double x, double g, double a1, double& lp, double& bp, double& hp)
		{
			constexpr double k = 1.41421356237309505;
			hp = (x - (k + g) * s1 - s2) * a1;
			const double v1 = g * hp;
			bp = v1 + s1;
			s1 = bp + v1;
			const double v2 = g * bp;
			lp = v2 + s2;
			s2 = lp + v2;
		}
	};
	// LR4 の分割(バターワース 2 次を 2 段)
	struct Split
	{
		Svf a, lpb, hpb;
		void run (double x, double g, double a1, double& lo, double& hi)
		{
			double lp, bp, hp, t1, t2;
			a.run (x, g, a1, lp, bp, hp);
			lpb.run (lp, g, a1, lo, t1, t2);
			hpb.run (hp, g, a1, t1, t2, hi);
		}
	};
	struct Coef
	{
		double g = 0.0, a1 = 1.0;
		void set (double hz, double sr);
	};
	struct Band
	{
		double gr = 0.0, ms = 0.0;
		double attackCoef = 0.0, releaseCoef = 0.0;
		double gainCur = 1.0, gainTarget = 1.0; // メイクアップ × ソロ / オフの扱い(線形)
		double compAmt = 1.0, compTarget = 1.0; // 下げ幅をかける割合(オフで 0)
	};

	static constexpr int kMaxCh = 2;
	double sr_ = 48000.0;
	Params p_;
	Coef c1_, c2_;
	Split split1_[kMaxCh], split2_[kMaxCh];
	Svf allpass_[kMaxCh];
	Band band_[kBands];
	double rmsCoef_ = 0.0, smoothCoef_ = 0.001;
	double masterCur_ = 1.0, masterTarget_ = 1.0;
	double bypassMix_ = 0.0, bypassStep_ = 0.0;
};

} // namespace MultiComp
