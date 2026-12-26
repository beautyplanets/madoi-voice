// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: 状態変数フィルタ(TPT 形式)で歯擦音の帯域を取り出し、しきい値を超えた分だけ下げる
// 参照元: 特定の文献は無く、一般的な手法に基づく独自実装
#pragma once

#include "plugids.h"

#include <cmath>

namespace DeEsser {

struct Params
{
	double freq = kSpecFreq.def;
	double width = kSpecWidth.def;
	double threshold = kSpecThreshold.def;
	double range = kSpecRange.def;
	double releaseMs = kSpecRelease.def;
	int shape = kDefShape;
	int mode = kDefMode;
	int detect = kDefDetect;
	int listen = kDefListen;
	bool bypass = false;
};

// ベルの幅(オクターブ)→ SVF の減衰係数 R(= 1 / 2Q)
double widthToR (double octaves);

// 下げ幅(dB, 正)を求める(ソフトニー付き、比 5:1、最大 range)
double computeReduction (double overDb, double range);

// 画面用: 周波数 hz での特性(dB)。gain は帯域にかかっている倍率(1 = 下げていない)
double responseDb (double hz, const Params& p, double gain, double sampleRate);

//------------------------------------------------------------------------------
// ディエッサー本体(遅延なし)
//  1. 各チャンネルを状態変数フィルタ(TPT SVF)に通し、帯域の成分を取り出す
//       ベル: 正規化したバンドパス(中心で 1)
//       ハイ: 2 次ハイパス
//  2. 帯域成分の包絡(アタック 1ms、戻りはパラメータ)を L/R の大きい方で取る
//     相対モードでは全帯域の包絡との差(dB)を使う
//  3. しきい値を超えた分から下げ幅を決め、
//       帯域型(ベル): y = x + (g − 1)·帯域成分(= 中心で g 倍。g = 1 なら完全に元どおり)
//       帯域型(ハイ): 2 次のハイシェルフ(Q 0.707)で高域を g 倍。行き過ぎ(山)はできない
//       全体型: y = g·x
//  バイパスは 10ms のクロスフェード。
//------------------------------------------------------------------------------
class Dsp
{
public:
	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p) { target_ = p; }

	// in と out は同じバッファでもよい。maxReduction / maxLevel に、このブロックの最大を返す
	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, float& maxReduction,
	              float& maxLevel);

private:
	static constexpr int kSub = 32; // 係数を更新する間隔(サンプル)

	void updateCoefficients ();

	double sr_ = 48000.0;
	Params target_;
	double freqCur_ = kSpecFreq.def;
	double widthCur_ = kSpecWidth.def;
	double g_ = 0.0, r_ = 0.7, h_ = 1.0;
	double s1_[2] = {0, 0}, s2_[2] = {0, 0};
	double a1_[2] = {0, 0}, a2_[2] = {0, 0}; // ハイの下げ用のシェルフ(SVF)
	double envBand_ = 0.0, envFull_ = 0.0;
	double attack_ = 0.0;
	double bypassMix_ = 0.0; // 0 = 処理あり、1 = 素通し
	double bypassStep_ = 0.0;
	double smooth_ = 0.0; // 周波数・幅の追従(サブブロックごと)
};

} // namespace DeEsser
