// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: 帯域ごとの突き出しを両隣との差で測り、ふだんの形を超えた分だけ動的なベル型カットで下げる
// 参照元: 特定の文献は無く、一般的な手法に基づく独自実装
#pragma once

#include "plugids.h"

#include <vector>

namespace Resonance {

struct Params
{
	double amount = kSpecAmount.def; // %
	double sens = kSpecSens.def;     // %
	int lookaheadMs = 10;
	double rangeLow = kSpecRangeLow.def;
	double rangeHigh = kSpecRangeHigh.def;
	bool listen = false;
	bool bypass = false;
};

// 1 ブロックの結果(画面用)。ブロックの間の最大
struct Meter
{
	float cutDb[kBands] = {};
	float hold = 0.0f; // 無声音・無音で止めている割合
	float levelDb = -200.0f;
};

//------------------------------------------------------------------------------
// 中高域の共鳴の動的な抑制(段階 1: 6 バンド)。本体の音を先読みのぶん遅らせ、検出は遅らせる前の音で行う
//  バンド: 対象帯域(既定 1〜8kHz)を対数で 6 等分。検出には両外側に 1 つずつ足した 8 個を使う
//  検出(入力は左右の平均)
//   - 各バンドを帯域通過(2 次を 2 段)で取り出し、パワーを追う(立ち上がり 10ms、戻り 80ms)
//   - ふだんの声を覚える: 150Hz〜1.5kHz に対する各バンドの大きさ(声の形)と、150Hz〜1.5kHz の大きさを、
//     声の区間だけで平均する(30 秒。始めは速く覚える)。形は決めておいた値から始める
//   - 超えた量 = そのバンドが、ふだんの自分の大きさよりどれだけ大きいか(dB)。ふだんの声でも母音や強弱で 10dB ほどは
//     揺れるので、しきい値は敏感さ 50% で 12dB(0% で 16dB、100% で 8dB)。耳に痛くなりにくい 2kHz より下は 1 オクターブで 3dB 上げる
//   - 突き出し = ふだんの形からのずれ − 全バンドのずれの平均の半分。声全体が大きくなっただけなら 0 のまま。0〜4dB で 0〜1 の重みにする
//   - カットの目標 = 超えた量のしきい値を上回った分 × 突き出しの重み。最大は量で決まる(100% で 10dB)
//   - 何十秒も同じ所に出続ける山は「ふだんの形」として覚えられ、だんだん効かなくなる。
//     ずっと出ている山は声の形とみなし、静的な補正(MadoiBendEQ)の領分とする
//   - 無声音で止める: 5kHz 以上が 150Hz〜1.5kHz より大きい(サ行・息)ほど目標を 0 に近づける(差 12dB 以上で全部効く)
//   - 無音で止める: 150Hz〜1.5kHz が -65dBFS 以下で 0、-55dBFS 以上で全部効く
//  抑制
//   - 各バンドの中心にベル型のカット(状態変数フィルタ、幅はバンドと同じ)を 6 つ直列に置き、カット量を動かす
//   - カット量の動き: 効き始め 10ms、戻り 120ms(dB で)。音高が動いて共鳴が隣のバンドに移ると、カットも移る
//  先読み: 0〜40ms(1ms 刻み)。変えたときは古い遅延と新しい遅延を 10ms かけて入れ替える
//  「抑えている成分だけを聞く」: 遅らせた入力 − 出力 を出す
//  左右は同じだけ下げる
//------------------------------------------------------------------------------
class Dsp
{
public:
	static constexpr int kMaxChannels = 2;

	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p);
	int latencySamples () const { return delay_; }

	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m);

	// 試験用
	double cutDb (int band) const { return cut_[band]; }
	double centerHz (int band) const { return center_[band + 1]; }
	double stickDb (int band) const { return stick_[band]; }
	double holdAmount () const { return hold_; }

private:
	struct Biquad
	{
		double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
		double z1 = 0, z2 = 0;
		double run (double x)
		{
			const double y = b0 * x + z1;
			z1 = b1 * x - a1 * y + z2;
			z2 = b2 * x - a2 * y;
			return y;
		}
		void clear () { z1 = z2 = 0; }
	};
	static Biquad bandpass (double fc, double q, double sr);
	static Biquad lowpass (double fc, double q, double sr);
	static Biquad highpass (double fc, double q, double sr);

	void layoutBands ();
	void decide ();
	void updateBell (int b);

	double sr_ = 48000.0;
	Params p_;
	double lo_ = 0.0, hi_ = 0.0; // 今のバンド配置の帯域
	double center_[kBands + 2] = {};
	double q_ = 2.87;

	// 検出
	Biquad det1_[kBands + 2], det2_[kBands + 2];
	double env_[kBands + 2] = {};
	Biquad lmHp_, lmLp_, hfHp_;
	double lm_ = 0.0, hf_ = 0.0;
	double lmEnv_ = 0.0; // 150Hz〜1.5kHz のパワー(バンドと同じ速さで追う。形を測るときの基準)
	double aAtt_ = 0, aRel_ = 0, aGate_ = 0;
	int decimate_ = 0;
	double hold_ = 0.0;

	// 抑制
	double cut_[kBands] = {};    // 今のカット量(dB、正)
	double target_[kBands] = {}; // 目標
	double stick_[kBands] = {};  // 声全体の形の中での突き出し(試験用)
	double shape_[kBands + 2] = {}; // ふだんの形(150Hz〜1.5kHz に対する各バンドの dB)
	double loudAvg_ = 0.0;          // ふだんの声の大きさ(150Hz〜1.5kHz、dB)
	double learned_ = 0.0;          // 覚えた時間(声の区間の秒数)
	double aCutAtt_ = 0, aCutRel_ = 0;
	double applied_[kBands];     // 係数を計算したカット量
	double g_[kBands] = {}, k_[kBands] = {}, a1_[kBands] = {}, a2_[kBands] = {}, a3_[kBands] = {}, m1_[kBands] = {};
	double ic1_[kBands][kMaxChannels] = {}, ic2_[kBands][kMaxChannels] = {};

	// 先読み(遅延線)
	std::vector<float> line_[kMaxChannels];
	long long lineMask_ = 0;
	long long pos_ = 0;
	int delay_ = 480;
	int oldDelay_ = 480; // 入れ替え中の古い遅延
	int xfade_ = 0, xfadeLen_ = 480;
};

} // namespace Resonance
