// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: ヒステリシスとホールドを持つゲート / ダッキング
// 参照元: 特定の文献は無く、一般的な手法に基づく独自実装
#pragma once

#include "plugids.h"

namespace Gate {

struct Params
{
	double threshold = kSpecThreshold.def;
	double hysteresis = kSpecHysteresis.def;
	double range = kSpecRange.def;
	double attackMs = kSpecAttack.def;
	double holdMs = kSpecHold.def;
	double releaseMs = kSpecRelease.def;
	double keyHpf = kSpecKeyHpf.def;
	double keyLpf = kSpecKeyLpf.def;
	bool duck = false;
	bool external = false;
	bool listen = false;
	bool bypass = false;
};

//------------------------------------------------------------------------------
// ゲート / ダッキング(遅延なし)
//  キー → 低域・高域カット → ピーク検出(上がるのは即時、下がるのは約 10ms)
//  しきい値を超えたら「働く」、しきい値 − ヒステリシス を下回ってホールド時間が過ぎたら「戻る」
//  (ヒステリシスがあるので、しきい値付近でバタバタ開閉しない)
//  ゲート: 働く = 開く(0dB)、戻る = −レンジ。ダッキング: 働く = −レンジ、戻る = 0dB
//  ゲインは dB で、働く向きはアタック、戻る向きはリリースの時定数で動く
//------------------------------------------------------------------------------
class Dsp
{
public:
	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p);

	// key: 外部キー(なければ nullptr)。reduction: 下げ幅の最大(dB)、level: キーのレベルの最大(dB)
	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, T* const* key, int keyChannels, int numSamples,
	              float& reduction, float& level);

private:
	struct Svf // TPT SVF(Q = 0.707)
	{
		double s1 = 0.0, s2 = 0.0;
		void run (double x, double g, double a1, double& lp, double& hp)
		{
			constexpr double k = 1.41421356237309505;
			hp = (x - (k + g) * s1 - s2) * a1;
			const double v1 = g * hp;
			const double bp = v1 + s1;
			s1 = bp + v1;
			const double v2 = g * bp;
			lp = v2 + s2;
			s2 = lp + v2;
		}
	};
	struct Coef
	{
		double g = 0.0, a1 = 1.0;
		void set (double hz, double sr);
	};

	static constexpr int kMaxCh = 2;
	double sr_ = 48000.0;
	Params p_;
	Coef hpfC_, lpfC_;
	bool hpfOn_ = false, lpfOn_ = false;
	Svf hpf_[kMaxCh], lpf_[kMaxCh];
	double env_ = 0.0, envCoef_ = 0.001;
	bool active_ = false;
	int holdLeft_ = 0;
	double gainDb_ = 0.0;
	double attackCoef_ = 0.1, releaseCoef_ = 0.01;
	double bypassMix_ = 0.0, bypassStep_ = 0.0;
	double listenMix_ = 0.0;
};

} // namespace Gate
