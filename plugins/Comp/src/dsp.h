// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: ピーク / RMS 検出とソフトニーの特性で下げ幅を決め、アタックとリリースの時定数で追う
// 参照元: 特定の文献は無く、一般的な手法に基づく独自実装
#pragma once

#include "plugids.h"

namespace Comp {

struct Params
{
	double threshold = kSpecThreshold.def; // dB
	double ratio = kSpecRatio.def;
	double knee = kSpecKnee.def;           // dB
	double attackMs = kSpecAttack.def;
	double releaseMs = kSpecRelease.def;
	double makeup = kSpecMakeup.def;       // dB
	bool rms = false;
	double mix = kSpecMix.def;             // %
	double scHpf = kSpecScHpf.def;         // Hz
	bool bypass = false;
};

// 入力レベル x(dB)に対する下げ幅(dB、正)。ソフトニー(2 次曲線でつなぐ)。画面と共用
double gainReduction (double x, double threshold, double ratio, double knee);

//------------------------------------------------------------------------------
// コンプ本体(遅延なし)
//  検出: L/R の大きい方(Peak)または 2 乗平均(RMS、約 10ms)。検出だけに低域カットをかけられる
//  下げ幅は dB のまま、増えるときはアタック、減るときはリリースの時定数で追う
//  出力 = 原音 × (1 − Mix) + 原音 × 下げ幅 × メイクアップ × Mix
//------------------------------------------------------------------------------
class Dsp
{
public:
	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p);

	// reduction: このブロックの下げ幅の最大(dB)、level: 検出レベルの最大(dB)
	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, float& reduction, float& level);

private:
	struct Hpf // 2 次のハイパス(TPT SVF、Q = 0.707)
	{
		double s1 = 0.0, s2 = 0.0;
		double run (double x, double g, double k, double a1)
		{
			const double hp = (x - (k + g) * s1 - s2) * a1;
			const double v1 = g * hp;
			const double bp = v1 + s1;
			s1 = bp + v1;
			const double v2 = g * bp;
			s2 = s2 + 2.0 * v2;
			return hp;
		}
	};

	double sr_ = 48000.0;
	Params p_;
	double attackCoef_ = 0.0, releaseCoef_ = 0.0, rmsCoef_ = 0.0;
	double hpfG_ = 0.0, hpfK_ = 1.41421356, hpfA1_ = 1.0;
	bool hpfOn_ = false;
	Hpf hpf_[2];
	double ms_ = 0.0;      // RMS 用の 2 乗平均
	double gr_ = 0.0;      // 今の下げ幅(dB)
	double makeupTarget_ = 1.0, makeupCur_ = 1.0;
	double mixTarget_ = 1.0, mixCur_ = 1.0;
	double smoothCoef_ = 0.001;
	double bypassMix_ = 0.0, bypassStep_ = 0.0;
};

} // namespace Comp
