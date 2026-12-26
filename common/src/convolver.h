// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "fft.h"

#include <complex>
#include <vector>

namespace Madoi {

//------------------------------------------------------------------------------
// 分割畳み込み用のフィルタ(FIR をブロックごとに FFT したもの)。
// 作成・破棄は音声スレッド以外で行う。
//------------------------------------------------------------------------------
struct FilterKernel
{
	double sampleRate = 0.0;
	int partitions = 0;
	std::vector<std::complex<float>> spectra; // partitions × (kBlock + 1)

	static FilterKernel* create (const std::vector<float>& taps, double sampleRate);
};

//------------------------------------------------------------------------------
// 均一分割の overlap-save 畳み込み(ブロック kBlock サンプル、FFT 長 2×kBlock)
//  - 入力を kBlock サンプルためてから処理するので、遅延は kBlock サンプル
//  - フィルタの差し替え時は、新旧の出力を kFadeSec かけてクロスフェード
//  - バイパスの切り替えも同じ時間でクロスフェード(素通し側も同じだけ遅らせる)
// prepare / reset / setKernelImmediate は音声スレッド以外から、
// process / startCrossfade / takeRetired は音声スレッドから呼ぶ。
//------------------------------------------------------------------------------
class Convolver
{
public:
	static constexpr int kBlock = 256;
	static constexpr int kBins = kBlock + 1;
	static constexpr int kMaxChannels = 2;
	static constexpr double kFadeSec = 0.02;

	~Convolver ();

	void prepare (double sampleRate, int maxPartitions);
	void reset ();
	bool isPrepared () const { return prepared_; }
	double sampleRate () const { return sampleRate_; }
	int maxPartitions () const { return maxPartitions_; }

	// 音声が止まっている間にフィルタを差し替える(古いものは破棄)
	void setKernelImmediate (FilterKernel* kernel);

	// 音声スレッド: 新しいフィルタへのクロスフェードを始める(受け付けたら true、所有権も移る)
	bool canAcceptKernel () const { return old_ == nullptr && retired_ == nullptr; }
	bool startCrossfade (FilterKernel* kernel);
	// 音声スレッド: クロスフェードが終わって不要になったフィルタを受け取る(破棄は別スレッドで)
	FilterKernel* takeRetired ()
	{
		FilterKernel* k = retired_;
		retired_ = nullptr;
		return k;
	}

	template <typename T>
	void process (T** in, T** out, int numChannels, int numSamples, bool bypass);

private:
	void processBlock (int numChannels, bool bypass);
	void convolve (int channel, const FilterKernel* kernel, float* dst);

	bool prepared_ = false;
	double sampleRate_ = 0.0;
	int maxPartitions_ = 0;
	int fadeBlocks_ = 1;

	FFT fft_;
	std::vector<float> re_, im_;
	std::vector<float> acc_; // 2 × kBins(実部・虚部)

	struct Channel
	{
		std::vector<float> input;   // 今ためている kBlock サンプル
		std::vector<float> prev;    // ひとつ前のブロック
		std::vector<float> output;  // 出力待ちの kBlock サンプル
		std::vector<std::complex<float>> fdl; // 入力スペクトルの遅延線 maxPartitions × kBins
		std::vector<float> wetNew, wetOld;
	};
	Channel ch_[kMaxChannels];
	int pos_ = 0;
	int head_ = 0;

	FilterKernel* cur_ = nullptr;
	FilterKernel* old_ = nullptr;
	FilterKernel* retired_ = nullptr;
	int fadePos_ = 0;
	float wetGain_ = 1.0f; // 1 = EQ 有効、0 = バイパス
};

template <typename T>
void Convolver::process (T** in, T** out, int numChannels, int numSamples, bool bypass)
{
	if (numChannels > kMaxChannels)
		numChannels = kMaxChannels;
	for (int i = 0; i < numSamples; ++i)
	{
		for (int c = 0; c < numChannels; ++c)
		{
			const float v = static_cast<float> (in[c][i]);
			ch_[c].input[pos_] = v;
			out[c][i] = static_cast<T> (ch_[c].output[pos_]);
		}
		if (++pos_ == kBlock)
		{
			processBlock (numChannels, bypass);
			pos_ = 0;
		}
	}
}

} // namespace Madoi
