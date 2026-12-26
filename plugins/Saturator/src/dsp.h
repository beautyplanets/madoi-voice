// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: 4 倍オーバーサンプリングした信号に、偏りをつけた tanh の波形整形をかけ、音量を自動でそろえる
// 参照元: 特定の文献は無く、一般的な手法に基づく独自実装
#pragma once

#include "plugids.h"

#include <vector>

namespace Saturator {

struct Params
{
	double amount = kSpecAmount.def; // %
	double mix = kSpecMix.def;       // %
	bool bypass = false;
};

// 1 ブロックの結果(画面用)
struct Meter
{
	float inDb = -200.0f;  // 入力の RMS(ブロックの間)
	float outDb = -200.0f; // 出力の RMS
	float compDb = 0.0f;   // 自動ゲイン補償の量
	float squashDb = 0.0f; // 飽和で削れた量(ピークで比べる)
};

//------------------------------------------------------------------------------
// ボーカル・サチュレーター
//  1. 4 倍オーバーサンプリング(線形位相 FIR 193 タップ。通過域 〜0.41fs、0.53fs 以上で -90dB)
//  2. 飽和: u = 持ち上げ × x に、tanh(u + b) − tanh(b) をかけ、小さい音での利得が 1 になるよう割り戻す
//     b(偏り)で偶数次の倍音を作る(テープ / 真空管風)。持ち上げ・偏りは量から決める
//     小さい音はほぼそのまま、大きい所ほど柔らかく丸まって、倍音が増え密度が上がる
//  3. 4 倍から元に戻す(同じ FIR)。直流を取る(5Hz の 1 次ハイパス)
//  4. 自動ゲイン補償: 入力と飽和した音の パワー(K 特性に近い重み: 100Hz 以下を下げ 2kHz 以上を少し上げる)を
//     0.4 秒で平均し、その比で飽和した音の大きさを合わせる(-6〜+12dB、30ms で動かす)
//     入力が -60dBFS 以下の間は補償の量を変えない(無音で持ち上がらないように)
//  5. 原音(同じだけ遅らせる)と Mix で混ぜる
//  遅延: FIR の遅れ = 48 サンプル(4 倍の側で 96 + 96)。サンプルレートによらず同じ
//  量・Mix の変化は 20ms でなめらかに。左右は同じ処理(補償の量は左右共通)
//------------------------------------------------------------------------------
class Dsp
{
public:
	static constexpr int kMaxChannels = 2;
	static constexpr int kOver = 4;
	static constexpr int kTaps = 193;               // 4 倍の側
	static constexpr int kPhaseTaps = (kTaps + kOver - 1) / kOver; // 49
	static constexpr int kLatency = (kTaps - 1) / kOver;            // 48

	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p) { p_ = p; }
	int latencySamples () const { return kLatency; }

	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m);

	// 試験用
	double compDb () const { return compDb_; }
	// 飽和の曲線(画面の図用): 入力 x(振幅)→ 出力(補償の前)
	static double curve (double x, double amountPercent);

private:
	struct Weight // 補償の重み(2 次ハイパス 100Hz + 高域シェルフ +3dB @ 2kHz)
	{
		double hb0 = 1, hb1 = 0, hb2 = 0, ha1 = 0, ha2 = 0, hz1 = 0, hz2 = 0;
		double sb0 = 1, sb1 = 0, sb2 = 0, sa1 = 0, sa2 = 0, sz1 = 0, sz2 = 0;
		double run (double x);
		void clear () { hz1 = hz2 = sz1 = sz2 = 0; }
	};
	void setupWeight (Weight& w) const;

	double sr_ = 48000.0;
	Params p_;
	double h_[kTaps] = {}; // 4 倍の側の FIR(利得は 1。補間では ×4 する)

	// 補間: 元のサンプルの履歴(位相ごとに h を間引いて畳み込む)
	std::vector<double> upHist_[kMaxChannels]; // 2 × kPhaseTaps(折り返しなしで読めるよう 2 重に書く)
	int upPos_ = 0;
	// 間引き: 4 倍の側の履歴
	std::vector<double> downHist_[kMaxChannels]; // 2 × kTaps
	int downPos_ = 0;

	// 原音の遅延
	std::vector<double> dry_[kMaxChannels];
	int dryPos_ = 0;

	double dcX_[kMaxChannels] = {}, dcY_[kMaxChannels] = {}, aDc_ = 0.0;

	// 補償
	Weight wIn_, wWet_;
	double pIn_ = 0.0, pWet_ = 0.0, aPow_ = 0.0;
	double compDb_ = 0.0, compSm_ = 1.0, aComp_ = 0.0;

	// なめらかに変える値
	double drive_ = 1.0, bias_ = 0.0, norm_ = 1.0, off_ = 0.0, mix_ = 1.0, aParam_ = 0.0;
	double tgtDrive_ = 1.0, tgtBias_ = 0.0, tgtMix_ = 1.0;
	double bypassMix_ = 1.0; // 1 = 効いている、0 = バイパス(20ms で移る)
	void updateTargets ();
};

} // namespace Saturator
