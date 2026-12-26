// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: 鏡像の音源の考え方による初期反射、臨界距離にもとづく残響の量、フィードバック・ディレイ・ネットワーク(FDN)による残響
// 参照元: 一般的な手法に基づく独自実装。初期反射の時間分布、距離の効き方、残響の量の係数は、既存製品の挙動を観察して近似した
#pragma once

#include "plugids.h"

#include <vector>

namespace Reverb {

struct Params
{
	double duckAmount = Madoi::kSpecDuckAmount.def; // %
	double duckSens = Madoi::kSpecDuckSens.def;     // %
	double duckRelease = Madoi::kSpecDuckRelease.def; // ms
	double roomSize = kSpecRoomSize.def;  // m³
	double distance = kSpecDistance.def;  // m
	double dimension = kSpecDimension.def;
	bool link = true;
	double balance = kSpecBalance.def;    // dB
	double decay = kSpecDecay.def;        // 秒
	double preDelay = kSpecPreDelay.def;  // ms(Link オフのとき)
	double density = kSpecDensity.def;
	double erLowCut = kSpecErLowCut.def;
	double revShelf = kSpecRevShelf.def;
	double erAbsorb = kSpecErAbsorb.def;
	double hiFreq = kSpecHiFreq.def;
	double lfFreq = kSpecLfFreq.def;
	double lfRatio = kSpecLfRatio.def;
	double hfRatio = kSpecHfRatio.def;
	double hfFreq = kSpecHfFreq.def;
	bool directOn = true, earlyOn = true, reverbOn = true;
	double directGain = 0.0, earlyGain = 0.0, reverbGain = 0.0; // dB
	bool bypass = false;

	bool sameRoom (const Params& o) const
	{
		return roomSize == o.roomSize && distance == o.distance && dimension == o.dimension && link == o.link &&
		       balance == o.balance && decay == o.decay && preDelay == o.preDelay;
	}
};

//------------------------------------------------------------------------------
// 部屋のモデル: パラメータから、原音・初期反射・残響のレベルと時刻を決める(処理と画面で共用)
//  - 初期反射 21 本: 鏡像の音源までの距離 r を部屋の大きさと Dimension から決め、
//      遅れ = (√(d² + r²) − d) / 音速、強さ = 壁の反射率^回数 × (d / (d + d0))^(0.3 + 1.2u)
//    近いほど原音に対して反射が弱く遅く、遠いほど強く詰まって来る(後の反射ほど距離の影響が大きい)
//  - 残響の量(Link オン): 臨界距離 rc = 0.057√(V / RT) を使い、残響/原音 ∝ (d / rc)²
//    Link オフ: Balance 0dB で残響と初期反射が同じエネルギー
//  - Balance で残響 ↔ 原音+反射を振り分け、最後に全体のエネルギーを 1 にそろえる(聞こえる音量をほぼ一定に)
//  - プリディレイ(Link オン): 最後の反射に合わせる
//------------------------------------------------------------------------------
struct RoomModel
{
	static constexpr int kTaps = 21;
	double tapMs[2][kTaps];   // [出力チャンネル][反射]
	double tapGain[2][kTaps];
	bool tapCross[2][kTaps];  // 反対側のチャンネルから取る
	double direct = 1.0;      // 原音の倍率
	double reverb = 0.0;      // 残響の倍率
	double preDelayMs = 20.0;
	double fdnScale = 1.0;    // 残響のループ長の倍率
	double reverbStartDb = -20.0; // 画面用: 残響の始まりのレベル(反射の棒と同じ目盛り)

	static RoomModel build (const Params& p);
};

// 画面用: 周波数 hz での残響時間(秒)
double decayAt (double hz, const Params& p);

//------------------------------------------------------------------------------
// リバーブ本体(遅延なし。原音はそのまま、反射と残響が後から付く)
//------------------------------------------------------------------------------
class Dsp
{
public:
	static constexpr int kLines = 8;
	static constexpr int kDiffusers = 4;

	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p) { target_ = p; }
	double duckDb () const { return ducker_.duckDb (); }
	bool singing () const { return ducker_.singing (); }

	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples);

private:
	struct Delay
	{
		std::vector<float> buf;
		int pos = 0;
		void init (int size) { buf.assign (static_cast<size_t> (size), 0.0f); pos = 0; }
		void clear () { std::fill (buf.begin (), buf.end (), 0.0f); }
		void push (float v)
		{
			buf[static_cast<size_t> (pos)] = v;
			if (++pos >= static_cast<int> (buf.size ())) pos = 0;
		}
		float read (double d) const // d サンプル前(小数可、1 以上)
		{
			const int n = static_cast<int> (buf.size ());
			const int i = static_cast<int> (d);
			const float f = static_cast<float> (d - i);
			int a = pos - i, b = a - 1;
			if (a < 0) a += n;
			if (b < 0) b += n;
			return buf[static_cast<size_t> (a)] + (buf[static_cast<size_t> (b)] - buf[static_cast<size_t> (a)]) * f;
		}
		float readInt (int d) const
		{
			int a = pos - d;
			if (a < 0) a += static_cast<int> (buf.size ());
			return buf[static_cast<size_t> (a)];
		}
	};
	struct Biquad
	{
		double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
		double run (double x)
		{
			const double y = b0 * x + z1;
			z1 = b1 * x - a1 * y + z2;
			z2 = b2 * x - a2 * y;
			return y;
		}
	};
	// 初期反射のタップ(サンプル単位にしたもの)
	struct Taps
	{
		int delay[2][RoomModel::kTaps];
		float gain[2][RoomModel::kTaps];
		bool cross[2][RoomModel::kTaps];
	};

	void startModel (const Params& p);
	void updateBlock ();

	double sr_ = 48000.0;
	Params target_, modelParams_;
	bool haveModel_ = false;
	Taps tapsCur_ {}, tapsNext_ {};
	double fade_ = 1.0, fadeStep_ = 0.0; // 0 → 1 で tapsNext_ へ
	double directTarget_ = 1.0, reverbTarget_ = 0.0, preTarget_ = 0.0, fdnTarget_ = 1.0;
	double directCur_ = 1.0, reverbCur_ = 0.0, preCur_ = 0.0, fdnCur_ = 1.0;
	double partCur_[3] = {1.0, 1.0, 1.0};
	double bypassMix_ = 0.0, bypassStep_ = 0.0;
	Madoi::Ducker ducker_; // 歌っている間だけ響きを下げる

	Delay erIn_[2];
	double shelfA_[2] {}, shelfB_[2] {}, revShelf_[2] {}; // 1 次ローパスの状態
	double hiCoef_ = 0.5, erGainA_ = 1.0, erGainB_ = 1.0, revShelfGain_ = 1.0;
	Biquad erLowCut_[2];
	double lastErLowCut_ = -1.0;

	Delay pre_[2];
	Delay diff_[2][kDiffusers];
	int diffLen_[2][kDiffusers] {};
	double diffCoef_ = 0.6;
	Delay lines_[kLines];
	double baseLen_[kLines] {};
	double gMid_[kLines] {}, kLo_[kLines] {}, kHi_[kLines] {};
	double lpLo_[kLines] {}, lpHi_[kLines] {};
	double loCoef_ = 0.1, hfCoef_ = 0.5;
	double lfoPhase_[kLines] {}, lfoInc_[kLines] {};
	double lfoDepth_ = 0.0;
	double outGain_ = 1.0;
};

} // namespace Reverb
