// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: 遅れを周期的に揺らした遅延線を重ねる(変調ディレイ)
// 参照元: 特定の文献は無く、一般的な手法に基づく独自実装
#pragma once

#include "plugids.h"

#include <cstdint>
#include <vector>

namespace Chorus {

struct Params
{
	int mode = kModeChorus;
	double rateHz = kSpecRate.def;
	double depth = 0.5;    // 0〜1
	double delayMs = kSpecDelay.def;
	double feedback = 0.0; // -0.95〜0.95
	int voices = 2;
	double width = 0.7;    // 0〜1
	double mix = 0.5;      // 0〜1
	double lowCut = kSpecLowCut.def;
	double highCut = kSpecHighCut.def;
	bool bypass = false;
};

struct Meter
{
	float phase = 0.0f;    // 揺れの位置(0〜1)
	float wetDb = -200.0f;
};

//------------------------------------------------------------------------------
// コーラス / フランジャー(元の声に遅延なし)
//  遅延線は左右 2 本(最大 40ms)。読む位置は 3 次補間
//  - 揺れの位置は 1 つ(0〜1 を速さで回す)。声 v の位置 = 位置 + v / 声の数、右は さらに + 広がり × 0.5
//  - 揺らした音 = 各声の和 ÷ √声の数。そこに低域・高域カット
//  - 繰り返し: 1 声目の揺らした音 × 繰り返し を遅延線に書き戻す(やわらかいクリップつき)
//  - 出力 = 元の声 × (1 − 割合) + 揺らした音 × 割合
//  - 遅れ・深さ・割合は 50ms でなめらかに変える(音程が飛ばないように)
//  - フランジャーのときは声は 1 つ
//------------------------------------------------------------------------------
class Dsp
{
public:
	static constexpr int kMaxVoices = 3;

	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p);

	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m);

private:
	struct Svf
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

	double sr_ = 48000.0;
	Params p_;
	std::vector<float> line_[2];
	uint32_t mask_ = 0, writePos_ = 0;
	double phase_ = 0.0;
	double delayMs_ = 0.0, depth_ = 0.0, mix_ = 0.0, fb_ = 0.0; // なめらかに
	double voiceGain_[kMaxVoices] = {1.0, 0.0, 0.0};       // 声の数の変化をなめらかに
	Coef hpC_, lpC_;
	bool hpOn_ = false, lpOn_ = false;
	Svf hp_[2], lp_[2];
	double fbSample_[2] = {0.0, 0.0};
};

} // namespace Chorus
