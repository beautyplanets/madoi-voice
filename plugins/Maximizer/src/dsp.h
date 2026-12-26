// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: 先読みした区間の必要なゲインの最小値を取り、移動平均でなめらかにするピークリミッター
// 参照元: 特定の文献は無く、一般的な手法に基づく独自実装
#pragma once

#include "plugids.h"

#include <vector>

namespace Maximizer {

struct Params
{
	double threshold = kSpecThreshold.def; // dB
	double ceiling = kSpecCeiling.def;     // dB
	double releaseMs = kSpecRelease.def;
	bool bypass = false;
};

//------------------------------------------------------------------------------
// マキシマイザー(先読みつきのピークリミッター)
//  1. 入力を (天井 − しきい値) dB 持ち上げる
//  2. 各サンプルで、天井に収めるのに必要なゲイン r = min(1, 天井 / |x|)(L/R の大きい方)
//  3. 先読み L サンプル + 1 の区間の最小値を取り(下がるときは即時)、上がるときはリリースで戻す
//  4. それを L サンプルの移動平均でなめらかにして、L サンプル遅らせた音にかける
//     (移動平均の範囲はすべて区間の最小値以下なので、遅らせた音は必ず天井以下になる)
//  5. 念のため最後に天井でクリップ
//------------------------------------------------------------------------------
class Dsp
{
public:
	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p);
	int latency () const { return look_; }

	// reduction: このブロックの下げ幅の最大(dB)、level: 入力のピーク(dB、持ち上げる前)
	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, float& reduction, float& level);

private:
	static constexpr int kMaxCh = 2;
	double sr_ = 48000.0;
	Params p_;
	int look_ = 72;
	double releaseCoef_ = 0.001, smoothCoef_ = 0.001;
	double gainTarget_ = 1.0, gainCur_ = 1.0;     // 持ち上げ量(線形)
	double ceilTarget_ = 1.0, ceilCur_ = 1.0;     // 天井(線形)
	double env_ = 1.0;
	double boxSum_ = 0.0;
	int pos_ = 0;
	std::vector<double> box_;                 // 移動平均用(リング、長さ look_)
	std::vector<double> wet_[kMaxCh];         // 持ち上げた音を遅らせる(リング、長さ look_ + 1)
	std::vector<double> dry_[kMaxCh];         // 原音を遅らせる(バイパス用)
	// 区間の最小値: 単調キュー(値, 位置)
	std::vector<double> qVal_;
	std::vector<long long> qIdx_;
	int qHead_ = 0, qTail_ = 0;
	long long n_ = 0;
	double bypassMix_ = 0.0, bypassStep_ = 0.0;
};

} // namespace Maximizer
