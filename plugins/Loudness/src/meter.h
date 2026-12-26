// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: K 特性とゲートによるラウドネスの計測、4 倍オーバーサンプリングによるトゥルーピーク
// 参照元: ITU-R BS.1770-4 / EBU R 128 / EBU Tech 3341, 3342
#pragma once

#include "plugids.h"

#include <cmath>

namespace Loudness {

//------------------------------------------------------------------------------
// ラウドネスの計測(ITU-R BS.1770-4、EBU Tech 3341 / 3342)
//  K 特性(高域シェルフ + ハイパス)をかけ、L + R の平均 2 乗から LUFS を出す
//  - 瞬時: 400ms、短期: 3s(100ms ごとに更新)
//  - 統合: 400ms のブロック(100ms ずつずらす)を、絶対ゲート -70LUFS・相対ゲート -10LU で平均
//  - LRA: 短期の値を絶対ゲート -70・相対ゲート -20LU でふるい、10%〜95% の幅
//  統合と LRA は 0.1LU 刻みのヒストグラムで持つ(何時間でもメモリが増えない)
//  - トゥルーピーク: 4 倍オーバーサンプリング(48 タップの補間フィルタ)
//------------------------------------------------------------------------------
class Meter
{
public:
	void prepare (double sampleRate);
	void reset ();

	template <typename T>
	void process (T* const* in, int numChannels, int numSamples);

	// 最後に計算した値(音声スレッドから読む)
	double momentary () const { return momentary_; }
	double shortTerm () const { return shortTerm_; }
	double integrated () const;
	double lra () const;
	double truePeakMax () const { return toDb (tpMax_); }
	double takeBlockTruePeak ()
	{
		const double v = toDb (tpBlock_);
		tpBlock_ = 0.0;
		return v;
	}
	double seconds () const { return blocksTotal_ * 0.1; }

	// テスト用
	static double toDb (double amp);

private:
	struct Biquad
	{
		double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
		double z1[2] {}, z2[2] {};
		double run (int c, double x)
		{
			const double y = b0 * x + z1[c];
			z1[c] = b1 * x - a1 * y + z2[c];
			z2[c] = b2 * x - a2 * y;
			return y;
		}
	};
	static constexpr int kHistBins = 800;  // -70 〜 +10 LUFS、0.1LU 刻み
	static constexpr int kTpPhases = 4, kTpTaps = 12;

	void endOfSubBlock ();
	static int binOf (double lufs);
	static double lufsOf (double meanSquare) { return -0.691 + 10.0 * std::log10 (meanSquare > 1e-20 ? meanSquare : 1e-20); }

	double sr_ = 48000.0;
	Biquad shelf_, hp_;
	int subLen_ = 4800;          // 100ms のサンプル数
	int subPos_ = 0;
	double subSum_ = 0.0;
	double sub_[30] {};          // 直近 3 秒分の 100ms ごとの 2 乗和
	int subIndex_ = 0, subCount_ = 0;
	double momentary_ = kFloorLufs, shortTerm_ = kFloorLufs;

	// 統合: 400ms ブロックの LUFS のヒストグラム(回数と、2 乗平均の合計)
	long long intCount_[kHistBins] {};
	double intEnergy_[kHistBins] {};
	// LRA: 短期の値のヒストグラム
	long long lraCount_[kHistBins] {};
	long long blocksTotal_ = 0;

	// トゥルーピーク
	double tpCoef_[kTpPhases][kTpTaps] {};
	double tpHist_[2][kTpTaps] {};
	int tpPos_ = 0;
	double tpMax_ = 0.0, tpBlock_ = 0.0;
};

} // namespace Loudness
