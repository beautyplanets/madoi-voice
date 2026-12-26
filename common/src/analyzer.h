// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "fft.h"

#include <cstdint>
#include <vector>

namespace Madoi {

class SampleRing;

//------------------------------------------------------------------------------
// スペクトル解析(GUI スレッドで動かす)
//  - 共有リングバッファから直近 N サンプルを取り、Blackman-Harris 窓 + FFT
//  - 20Hz〜20kHz を対数等間隔に kPoints 点へ割り当て、1/12 oct で周波数方向に平滑化
//  - 4.5dB/oct の傾き補正(1kHz 基準。一般的なミックスが平らに近く見える値)
//  - 時間方向は「上がるのは速く、下がるのはゆっくり」
// 0dBFS のサイン波が 0dB(傾き補正前)になるように正規化している。
//------------------------------------------------------------------------------
class SpectrumAnalyzer
{
public:
	static constexpr int kPoints = 1024;
	static constexpr double kMinHz = 20.0;
	static constexpr double kMaxHz = 20000.0;
	static constexpr double kSlopeDbPerOct = 4.5;
	static constexpr double kSmoothOct = 1.0 / 12.0;
	static constexpr double kAttackSec = 0.01;
	static constexpr double kReleaseSec = 0.55;
	static constexpr float kFloorDb = -200.0f;

	SpectrumAnalyzer ();

	// dt: 前回呼んでからの経過秒数。ring が nullptr なら減衰だけ行う。
	void update (const SampleRing* ring, double sampleRate, double dt);

	int pointCount () const { return kPoints; }
	float levelDb (int i) const { return display_[i]; }
	double pointHz (int i) const;
	// 任意の周波数での表示値(点の間は線形補間)
	float levelAtHz (double hz) const;

	int fftSize () const { return n_; }
	double sampleRate () const { return sr_; }

private:
	void configure (double sampleRate);
	void decay (double dt);

	struct PointMap
	{
		int lo = 0, hi = -1; // 平均をとるビン範囲(hi < lo なら補間を使う)
		double center = 0.0; // 補間用のビン位置
		float slopeDb = 0.0f;
		bool valid = false;  // ナイキストを超える点は false
	};

	FFT fft_;
	int n_ = 0;
	double sr_ = 0.0;
	std::vector<float> window_;
	std::vector<float> time_;
	std::vector<float> re_, im_;
	std::vector<double> power_;
	std::vector<double> prefix_;
	std::vector<PointMap> map_;
	std::vector<float> display_;
	uint64_t lastWritePos_ = 0;
	double idle_ = 0.0;
	float norm_ = 1.0f;
};

} // namespace Madoi
