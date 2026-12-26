// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: 遅延の長さをゆっくり不規則に揺らした声を重ねる(音程は測らない)
// 参照元: 特定の文献は無く、一般的な手法に基づく独自実装
#pragma once

#include "plugids.h"

#include <cstdint>
#include <vector>

namespace Doubler {

struct Params
{
	int voices = 2;
	double delayMs = kSpecDelay.def;
	double spreadMs = kSpecSpread.def;
	double pitchCents = kSpecPitch.def;
	double rateHz = kSpecRate.def;
	double width = kSpecWidth.def; // %
	double levelDb = kSpecLevel.def;
	double lowCut = kSpecLowCut.def;
	double highCut = kSpecHighCut.def;
	bool bypass = false;
};

//------------------------------------------------------------------------------
// ダブラー(元の声に遅延なし)
//  入力(チャンネルの平均)→ 低域・高域カット → 遅延線
//  重ねる声 1 本ごとに、遅延線を「中心の遅れ + 声ごとの差 + ゆっくりした揺れ」の位置で読む(3 次補間)
//   揺れ: でたらめな目標値へ、cos の形でなめらかに移る(1 区間 ≒ 1/速さ 秒、長さも少しばらつかせる)
//   遅れが変わる速さが、そのまま音程のずれになる(セント ≒ 1731 × 遅れの変化率)。
//   「音程の揺れ」が平均的な揺れの大きさになるように、揺れの幅(ms)を決める(上限 25ms)
//  声は左右に並べる(1 本 = 中央、2 本 = 左右、3 本 = 左・中・右、4 本 = 左・左寄り・右寄り・右)。等パワーの定位
//  重ねる声の合計の大きさ = レベル(声の本数で割る)
//------------------------------------------------------------------------------
class Dsp
{
public:
	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p);

	// cents / delayMs: 各声の今の音程のずれ(セント)と遅れ(ms)。画面用
	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, float* cents, float* delayMs);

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
	struct Voice
	{
		uint32_t rng = 1;
		double a = 0.0, b = 0.0; // 揺れ: 今の区間の始めと終わり(-1〜1)
		double pos = 0.0, len = 1.0;
		double delay = 0.0;      // 揺れを除いた遅れ(サンプル、なめらかに追従)
		double lastRead = 0.0;   // 直前に読んだ遅れ(サンプル)
		float cents = 0.0f;
		double nextRandom ();    // -1〜1
	};

	double read (double delaySamples) const;

	double sr_ = 48000.0;
	Params p_;
	Coef hpC_, lpC_;
	bool hpOn_ = false, lpOn_ = false;
	Svf hp_, lp_;
	std::vector<float> buf_;
	uint32_t mask_ = 0, writePos_ = 0;
	Voice voice_[kMaxVoices];
	double wet_ = 0.0;         // 重ねる声の大きさ(倍率、バイパスで 0 へ)
	double panL_[kMaxVoices] {}, panR_[kMaxVoices] {};
	double panLCur_[kMaxVoices] {}, panRCur_[kMaxVoices] {};
};

} // namespace Doubler
