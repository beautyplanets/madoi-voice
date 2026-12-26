// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: フィルタとソフトクリップを通した帰還つきの遅延線
// 参照元: 特定の文献は無く、一般的な手法に基づく独自実装
#pragma once

#include "plugids.h"

#include <cstdint>
#include <vector>

namespace Delay {

struct Params
{
	double delayMs = kSpecTime.def;
	double feedback = 0.35;  // 0〜0.95
	double mixDb = kSpecMix.def;
	bool pingPong = false;
	double width = 0.6;      // 0〜1
	double lowCut = kSpecLowCut.def;
	double highCut = kSpecHighCut.def;
	double duckAmount = Madoi::kSpecDuckAmount.def; // %
	double duckSens = Madoi::kSpecDuckSens.def;     // %
	double duckRelease = Madoi::kSpecDuckRelease.def; // ms
	double wobble = 0.0;     // 0〜1
	bool bypass = false;
};

struct Meter
{
	float duckDb = 0.0f;   // 下げている量(正)
	bool singing = false;  // 歌っていると判定した
	float wetDb = -200.0f; // エコーの出力レベル
};

//------------------------------------------------------------------------------
// ディレイ(元の声に遅延なし)
//  遅延線は左右 2 本(最大 2.5 秒)。読む位置は 3 次補間
//  - 普通: 左右それぞれの入力を、それぞれの線で遅らせる。右は(広がり × 15%)だけ長くして広げる
//  - ピンポン: 入力(左右の平均)を左の線に入れ、左の出力を右へ、右の出力を左へ戻す。
//    エコーが左 → 右 → 左 … と交互に出る。広がりで左右の振り幅を決める
//  - 線に書く前に、低域・高域カット(繰り返すたびに削れる)と、やわらかいクリップ(暴走しない)
//  - 時間を変えたときは 100ms かけて移る(テープのように音程が少し動く)
//  - 揺れ: 遅れを 0.6Hz と 0.37Hz の正弦波で最大 ±2ms 動かす(左右で位相を変える)
//  - ダッキング: 歌っている間だけエコーを下げる(Reverb と共通の Madoi::Ducker。ducker.h を参照)
//------------------------------------------------------------------------------
class Dsp
{
public:
	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p);

	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m);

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
	double read (const std::vector<float>& b, double delay) const;
	double tone (int ch, double x);

	double sr_ = 48000.0;
	Params p_;
	std::vector<float> line_[2];
	uint32_t mask_ = 0, writePos_ = 0;
	double delay_ = 0.0;     // 今の遅れ(サンプル、なめらかに)
	Coef hpC_, lpC_;
	bool hpOn_ = false, lpOn_ = false;
	Svf hp_[2], lp_[2];
	Madoi::Ducker ducker_;   // ダッキング(Reverb と共通)
	double wet_ = 0.0;       // エコーの大きさ(倍率、なめらかに)
	double phase1_ = 0.0, phase2_ = 0.0;
};

} // namespace Delay
