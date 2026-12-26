// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: 音量・スペクトルの平坦さ・高域の割合と、YIN による有声の判定で息を見分け、先読みして下げる
// 参照元: 有声の判定は A. de Cheveigné, H. Kawahara, "YIN, a fundamental frequency estimator for speech and music", J. Acoust. Soc. Am. 111(4), 1917-1930, 2002。判定の組み合わせは独自実装
#pragma once

#include "fft.h"
#include "pitchtrack.h"
#include "plugids.h"

#include <cstdint>
#include <vector>

namespace Breath {

struct Params
{
	double reductionDb = kSpecReduction.def;
	double marginDb = kSpecMargin.def;
	double floorDb = kSpecFloor.def;
	double sens = kSpecSens.def;
	bool listen = false;
	bool bypass = false;
};

// 1 区間(10ms)の結果(画面用)
struct FrameInfo
{
	float levelDb = -200.0f;
	int state = 0; // 0 = その他、1 = 声、2 = 息の候補、3 = 下げた
	float voiceRefDb = -24.0f;
};

struct Meter
{
	float levelDb = -200.0f;
	int state = 0;
	float reduceDb = 0.0f;
	float voiceRefDb = -24.0f;
	bool hasFrame = false;
};

//------------------------------------------------------------------------------
// ブレス(息の音)の抑制。遅延 = 先読み 8 区間 + 窓の半分 + 区間の半分(48kHz で 4592 サンプル = 約 96ms)
//  1. 10ms ごとに、直近 1024 点(48kHz)の窓で
//       レベル、スペクトルの平らさ(300Hz〜8kHz)、4kHz 以上の割合、声かどうか(MadoiTune の音程の検出)を調べる
//  2. 息の候補: 声ではない / 下限より大きい / 声の大きさの目安 − 声との差 より小さい /
//                平らさがしきい値以上 / 4kHz 以上の割合が -3dB 未満
//     雑音の大きさの目安(区間のレベルの最小を追う。上がるのは 2dB/秒まで)より 8dB 以上大きいことも条件にする
//     (エアコンなどの続く雑音を息とみなさない)
//     1 区間だけ候補から外れても、前後が候補なら候補とみなす(息の途中で途切れないように)
//  3. 候補が 8 区間(80ms)以上続く所を「息」とする。先読みがあるので、息の出だしから下げられる
//  4. 声の大きさの目安: 声の区間のレベルを、約 2 秒でゆっくり追う
//  5. ゲインは下げるとき 8ms、戻すとき 25ms でなめらかに変える
//  入力は左右の平均で調べ、ゲインは全チャンネルに同じだけかける
//------------------------------------------------------------------------------
class Dsp
{
public:
	static constexpr int kLookahead = 8; // 判定に使う先の区間の数
	static constexpr int kMinFrames = 8; // 息とみなす最短の長さ(区間の数)
	static constexpr int kMaxChannels = 2;

	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p) { p_ = p; }
	int latencySamples () const { return delay_; }

	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m);

private:
	struct Frame
	{
		float levelDb = -200.0f;
		bool voiced = false;
		bool cand = false;
	};
	void analyzeFrame ();
	void decide (long long k);
	Frame& frame (long long k) { return hist_[static_cast<int> (k & (kHist - 1))]; }
	bool filled (long long k); // 1 区間の途切れを埋めた候補

	double sr_ = 48000.0;
	Params p_;
	int hop_ = 480, win_ = 1024, delay_ = 4352;
	Tune::PitchTracker tracker_;
	Madoi::FFT fft_;
	std::vector<float> window_, re_, im_, inRing_;
	int inPos_ = 0, sinceHop_ = 0;
	int lo300_ = 0, hi8k_ = 0, bin4k_ = 0, bin100_ = 0;

	// 区間の記録(リング)。最新の区間 = head_ - 1
	static constexpr int kHist = 64;
	Frame hist_[kHist];
	long long frames_ = 0;  // 調べた区間の数
	long long samples_ = 0; // 入れたサンプルの数
	int runBack_ = 0;       // 判定した区間で終わる、候補の続いた長さ
	double voiceRef_ = -24.0;
	double noiseDb_ = 0.0;  // 雑音の大きさの目安(区間のレベルの最小を追う)

	// 出力側(遅延線)
	std::vector<float> delayLine_[kMaxChannels];
	std::vector<float> targetRing_; // 入力サンプルごとのゲイン目標(遅延線と同じ長さ)
	unsigned mask_ = 0;
	double gain_ = 1.0;
	FrameInfo lastInfo_;
	bool newInfo_ = false;
};

} // namespace Breath
