// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: RNNoise(学習済みの再帰型ニューラルネットによるノイズ抑制)を使う。原音との混合と無声ゲートは独自
// 参照元: J.-M. Valin, "A Hybrid DSP/Deep Learning Approach to Real-Time Full-Band Speech Enhancement", arXiv:1709.08243, 2018 / 同梱ソースの取得元は external\rnnoise\UPSTREAM.txt
#pragma once

#include "plugids.h"

#include <cstdint>
#include <vector>

struct DenoiseState;

namespace Denoise {

struct Params
{
	double reductionDb = kSpecReduction.def;
	double gateDepthDb = kSpecGateDepth.def;
	double vadThresh = 0.5; // 0〜1
	double gateHoldMs = kSpecGateHold.def;
	bool bypass = false;
};

struct Meter
{
	float inDb = -200.0f, outDb = -200.0f, removedDb = -200.0f;
	float vad = 0.0f;
	float gateDb = 0.0f; // 下げている量(正)
};

//------------------------------------------------------------------------------
// 窓つき sinc による補間。輪になった入れ物から、小数の位置の値を読む
//------------------------------------------------------------------------------
class Resampler
{
public:
	// ratio = 出力のレート / 入力のレート
	void prepare (double ratio);
	int half () const { return half_; } // 読む位置より先に要るサンプル数
	// 位置 = whole + frac(0〜1)。mask は入れ物の大きさ − 1
	double read (const std::vector<float>& ring, unsigned mask, int64_t whole, double frac) const;

private:
	static constexpr int kPhases = 256;
	int half_ = 0;
	std::vector<float> table_; // [位相][係数]
};

//------------------------------------------------------------------------------
// ノイズ抑制(RNNoise。48kHz での遅延は 960 サンプル = 20ms)
//  - 480 サンプル(10ms)ずつ RNNoise に通す。チャンネルごとに別々の状態
//    (枠にためる分 10ms + RNNoise の中の遅れ 10ms = 20ms)
//  - 出力 = 抑えた音 +(元の音 − 抑えた音)× 10^(−抑える量/20)
//    元の音も 20ms 遅らせて合わせる
//  - ゲート: 声らしさ(全チャンネルの大きい方)がしきい値を下回ってから保持時間が過ぎたら、
//    全体をゲートの深さだけ下げる(下げるとき 150ms、戻すとき 5ms)
//  - 48kHz 以外では、RNNoise に渡す音だけ 48kHz に直し、結果を元のサンプルレートへ戻す(遅延は約 22ms)。
//    元の音は変換せずに遅らせるだけなので、バイパス中と「残す」分の音質は変わらない
//------------------------------------------------------------------------------
class Dsp
{
public:
	Dsp ();
	~Dsp ();
	void prepare (double sampleRate, int maxChannels);
	void reset ();
	void setParams (const Params& p) { p_ = p; }
	static constexpr int kFrame = 480;
	int latencySamples () const { return latency_; }

	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m);

private:
	void runFrame ();
	void release ();
	void pushResampled (); // 今の入力までで作れる 48kHz の音を作り、枠がたまるたびに RNNoise へ渡す

	double sr_ = 48000.0;
	bool native_ = true; // 48kHz(変換なし)
	int latency_ = 2 * kFrame;
	Params p_;
	int maxCh_ = 2;
	std::vector<DenoiseState*> st_;
	std::vector<std::vector<float>> inFrame_, outFrame_, dryRing_;
	int pos_ = 0;
	unsigned ringPos_ = 0;
	unsigned ringMask_ = 0;
	// 48kHz 以外のとき
	Resampler down_, up_;                  // 元 → 48kHz、48kHz → 元
	std::vector<std::vector<float>> wet48_; // RNNoise の出力(48kHz)
	int64_t rate_ = 48000;                  // 元のサンプルレート(整数)
	int64_t nIn_ = 0;                       // 受け取ったサンプル数
	int64_t n48_ = 0;                       // 作った 48kHz のサンプル数
	float vad_ = 0.0f;
	double holdLeft_ = 0.0;   // 保持の残り(サンプル)
	double gateGain_ = 1.0;   // ゲートの倍率
	double keep_ = 0.1;       // 元の音を残す割合(なめらかに)
};

} // namespace Denoise
