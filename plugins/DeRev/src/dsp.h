// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: 短時間フーリエ変換で各周波数の減り方を見て、設定した残響時間どおりに減っている分を残響とみなして下げる。箱鳴りは帯域のパワーの比較で検出する
// 参照元: 特定の文献は無く、一般的な手法に基づく独自実装
#pragma once

#include "fft.h"
#include "plugids.h"

#include <vector>

namespace DeRev {

struct Params
{
	double tailAmount = kSpecTailAmount.def; // %
	double boxAmount = kSpecBoxAmount.def;   // %
	double windowMs = kSpecWindow.def;
	double room = kSpecRoom.def;    // 秒
	double boxFreq = kSpecBoxFreq.def; // Hz
	double sensitivity = kSpecSensitivity.def; // %
	bool listen = false;
	bool bypass = false;
};

// 1 ブロックの結果(画面用)。ブロックの間の最大
struct Meter
{
	float tailDb = 0.0f; // Tail が引いている量(正)
	float boxDb = 0.0f;  // Box が引いている量(正)
	float levelDb = -200.0f;
};

//------------------------------------------------------------------------------
// 部屋の響きを引く(段階 1: 簡易型)
//  Tail(短時間フーリエ変換。長さ N = 分析窓以下の 2 のべき乗、ずらし N/4、窓は平方根ハン)
//   - 各周波数のパワーを追い(ならし 0.25)、少し前と比べた減り方 q を見る。間隔は残響時間の 1/6(50〜250ms)
//     「部屋の残響時間」で決まるその間隔ぶんの減り方 d まで減っていれば残響、減っていなければ声とみなす
//     残響らしさ = (1 − q) / (1 − d) を 0〜1 に収めたもの。続く声(q ≒ 1)と新しい声(q > 1)には触らない
//   - 利得 = 1 − 強さ × 残響らしさ。下限で止める(完全な無音にはしない)
//     強さ = 2 × 量、下限 = −24dB × 量(量 50% で強さ 1、下限 −12dB)。量 0 で何もしない
//   - 利得は周波数方向に 5 本でならし、下がるときだけ時間方向にもならす(ちらつく雑音を抑える)
//   - 声が鳴っている間は今のパワーが残響の見積もりよりずっと大きいので、利得はほぼ 1 のまま
//   - 左右は、平均の音で決めた同じ利得をそれぞれにかける
//  Box(時間領域。遅らせる前の音で検出し、Tail の出力にかける)
//   - 中心(既定 400Hz)と、その半分・倍の 3 つの帯域(1 オクターブ幅)のパワーをゆっくり追う(立ち上がり 50ms、戻り 300ms)
//   - 突き出し = 中心の dB − 両隣の平均。部屋の定在波は音が止んでも長く残るので、溜まると突き出しが大きくなる
//   - 声の形だけでも突き出すことがあるので、部屋で鳴っている証拠も見る: 声が止んだ後(大きさが 18dB 以上落ちた所)の
//     突き出しが、声の最中より大きければ、中心の帯域だけ長く残っている = 部屋の箱鳴りとみなす
//   - カット = (突き出し − しきい値) × 2。しきい値は証拠があれば 3dB、無ければ 7dB。最大は量で決まる(100% で 12dB)。中心にベル型のカット(Q 1.0)
//     1 オクターブ幅でゆっくり見るので、声の倍音の山(胸声の厚み)はならされて突き出しにくい
//   - カットの動き: 効き始め 30ms、戻り 200ms
//  遅延 = N − 1 サンプル(分析窓を変えると作り直す。一瞬途切れる)
//  「引いている成分だけを聞く」: 遅らせた入力 − 出力
//------------------------------------------------------------------------------
class Dsp
{
public:
	static constexpr int kMaxChannels = 2;

	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p);
	int latencySamples () const { return n_ - 1; } // フレームが埋まったサンプルで、その頭を出すので N − 1

	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m);

	// 試験用
	double boxCutDb () const { return boxCut_; }
	double tailDb () const { return tailDb_; }
	double ringEvidence () const; // 0〜1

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

	void configure (int n); // 長さ n で作り直す(確保済みの範囲で)
	void resizeHistory (double room);
	void processFrame (int nc);
	void updateBox ();

	double sr_ = 48000.0;
	Params p_;
	int numCh_ = 1;

	// Tail(短時間フーリエ変換)
	Madoi::FFT ffts_[7]; // 128〜8192
	const Madoi::FFT* fft_ = nullptr;
	int n_ = 1024, hop_ = 256, bins_ = 513, fill_ = 0, histFrames_ = 2, histPos_ = 0;
	std::vector<float> win_;
	float norm_ = 1.0f;
	std::vector<float> inBuf_[kMaxChannels], outAcc_[kMaxChannels], outHop_[kMaxChannels];
	std::vector<float> re_[kMaxChannels], im_[kMaxChannels];
	std::vector<float> mre_, mim_; // 平均の音
	std::vector<float> pNow_, pSmooth_, gain_, gTmp_;
	std::vector<float> hist_; // 過去のパワー(histFrames_ × bins_)
	double roomUsed_ = 0.6;
	int outPos_ = 0;
	double tailDb_ = 0.0;
	std::vector<float> dry_[kMaxChannels]; // 「聞く」とバイパス用の、同じだけ遅らせた入力
	int dryPos_ = 0;

	// Box
	Biquad bandC1_, bandC2_, bandL1_, bandL2_, bandH1_, bandH2_;
	double envC_ = 0, envL_ = 0, envH_ = 0;
	double aEnvAtt_ = 0, aEnvRel_ = 0, aCutAtt_ = 0, aCutRel_ = 0;
	// 声が止んだ後に中心の帯域だけ残るか(部屋の箱鳴りの証拠)
	void trackRing (double c, double l, double h);
	double fastC_ = 0, fastL_ = 0, fastH_ = 0, holdSum_ = 0, floorSum_ = 0;
	double tailStick_ = 0, voiceStick_ = 0;
	int tailCount_ = 0, voiceCount_ = 0;
	double aFast_ = 0, aHoldRel_ = 0, aTail_ = 0, aVoice_ = 0, floorRise_ = 1.0;
	double boxCut_ = 0.0, appliedBox_ = -1.0, appliedFreq_ = 0.0;
	double bg_ = 0, bk_ = 0, ba1_ = 0, ba2_ = 0, ba3_ = 0, bm1_ = 0;
	double bic1_[kMaxChannels] = {}, bic2_[kMaxChannels] = {};
	int decimate_ = 0;
	double detFreq_ = 0.0;

	double activeSm_ = 1.0, aActive_ = 0.0; // バイパスの切り替えをなめらかに
	double level_ = 0.0;
};

} // namespace DeRev
