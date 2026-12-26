// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: 帯域の成分を包絡で正規化し、チェビシェフ多項式で 2 倍音・3 倍音を作って足す
// 参照元: チェビシェフ多項式による倍音の生成は一般的な手法(波形整形)。歯擦音ガードなどは独自実装。空気感のシェルフは R. Bristow-Johnson, "Audio EQ Cookbook"
#pragma once

#include "plugids.h"

namespace Exciter {

struct Params
{
	double freq = kSpecFreq.def;
	double amount = 0.3;     // 0〜1
	double character = 0.3;  // 0〜1
	double airDb = 0.0;
	double airFreq = kSpecAirFreq.def;
	double guardDb = kSpecGuard.def;
	bool bypass = false;
};

struct Meter
{
	float harmDb = -200.0f;  // 足した倍音のレベル
	float inputDb = -200.0f; // 元の声のレベル
	float guardDb = 0.0f;    // 歯擦音で下げている量
};

//------------------------------------------------------------------------------
// エキサイター(遅延なし)
//  1. 元にする帯域: 入力に「周波数」の高域通過(2 次)と、上端(7.5kHz、44.1kHz なら 6.9kHz)の低域通過(2 次 × 2)
//  2. 帯域の包絡(ピーク、上がり 0.5ms・下がり 15ms)で割って ±1 にそろえ、チェビシェフ多項式で倍音を作る
//       2 倍音: T2(u) = 2u² - 1、3 倍音: T3(u) = 4u³ - 3u。包絡を掛け戻すので、倍音の大きさは帯域の大きさに比例する
//     帯域の上端を決めてあるので、3 倍音もナイキストを超えず、折り返しの雑音が出ない
//  3. 倍音に「周波数」の高域通過(2 次 × 2)をかけて、直流と低い所に出る差の音を取り除く
//  4. 歯擦音ガード: 5kHz 以上の包絡と全体の包絡の比が -12dB を超えると下げ始め、-3dB で「歯擦音で下げる量」まで下げる
//  5. 出力 = 入力 + 倍音 × 量 × ガード。最後に空気感(高域シェルフ)を全体にかける
//  量・空気感の変化は 20ms でなめらかにする。バイパスも同じ(倍音と空気感を 0 へ)
//------------------------------------------------------------------------------
class Dsp
{
public:
	static constexpr int kMaxChannels = 2;

	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p);

	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m);

	// 画面用: 空気感のシェルフの、ある周波数での持ち上げ(dB)
	static double shelfDb (double hz, double freq, double gainDb, double sampleRate);

private:
	struct Biquad
	{
		double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
	};
	struct State
	{
		double z1 = 0, z2 = 0;
		double run (const Biquad& c, double x)
		{
			const double y = c.b0 * x + z1;
			z1 = c.b1 * x - c.a1 * y + z2;
			z2 = c.b2 * x - c.a2 * y;
			return y;
		}
	};
	static Biquad highpass (double hz, double sr);
	static Biquad lowpass (double hz, double sr);
	static Biquad highShelf (double hz, double gainDb, double sr);
	void updateShelf (double gainDb);

	double sr_ = 48000.0;
	Params p_;
	Biquad srcHp_, srcLp_, harmHp_, sibHp_, shelf_;
	struct Channel
	{
		State srcHp, srcLp1, srcLp2, harmHp1, harmHp2, shelf;
		double env = 0.0;
	} ch_[kMaxChannels];
	State sibHp_s_;
	double sibEnv_ = 0.0, fullEnv_ = 0.0;
	double guardGain_ = 1.0;
	double amount_ = 0.0;     // なめらかに
	double airDb_ = 0.0;      // なめらかに
	double shelfDbSet_ = -1.0;
};

} // namespace Exciter
