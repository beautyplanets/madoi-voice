// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: 声の二乗平均から音量を追い、目標の大きさへゆっくり寄せる自動ゲイン制御
// 参照元: 一般的な手法に基づく独自実装。検出の重みと時定数は、既存製品の挙動を観察して近似した
#pragma once

#include "plugids.h"

namespace Leveler {

struct Params
{
	double target = kSpecTarget.def;
	double rangeDown = kSpecRangeDown.def;
	double rangeUp = kSpecRangeUp.def;
	double sensitivity = kSpecSensitivity.def;
	double speedMs = kSpecSpeed.def;
	double musicFollow = kSpecMusicFollow.def; // %
	double musicOffset = kSpecMusicOffset.def;
	double amount = kSpecAmount.def; // %
	bool bypass = false;
};

// 1 ブロック分の計測値(画面と出力パラメータ用)
struct Meter
{
	float inLevel = -200.0f;    // 入力の検出レベルの最大(dB)
	float outLevel = -200.0f;   // 出力の検出レベルの最大(dB)
	float rideMax = 0.0f;       // 補正量の最大・最小(dB)
	float rideMin = 0.0f;
	float rideLast = 0.0f;      // ブロックの最後の補正量
	float musicLevel = -200.0f; // 音楽のレベル(dB)
	float target = 0.0f;        // 実際の目標(dB)
	bool active = false;        // 補正を動かした
};

//------------------------------------------------------------------------------
// オートレベラー(遅延なし)
//  検出の重み: 200Hz の低域カット(2 次)+ 6kHz より上を 2dB 下げる
//  検出レベル: 二乗平均(時定数 90ms)
//  検出の包絡: 次の 2 つの大きい方
//    速い包絡(dB): 上がるとき 16ms、下がるとき 880ms
//    遅い包絡: 二乗平均を時定数 1.3 秒の 1 次フィルタ 2 段でならし、2.5dB 下げたもの
//    (長く大きい声が続いた後ほど、戻るのが遅くなる)
//  補正量 =(目標 − 包絡)× 寄せる割合。下げる上限〜上げる上限で止める
//  感度より小さい音(しゃべっていない間)では、包絡も補正も動かさない(保持)
//  速さ: 400ms を基準に、すべての時定数を(速さ ÷ 400)倍する
//  音楽: サイドチェーンの検出レベル(時定数 1 秒)+ オフセット へ、目標を割合の分だけ寄せる
//  計算は 16 サンプルごと。ゲインはその間を直線でつなぐ
//------------------------------------------------------------------------------
class Dsp
{
public:
	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p);

	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, T* const* key, int keyChannels, int numSamples,
	              Meter& m);

	double rideDb () const { return gainDb_; }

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
		void highpass (double hz, double sr);
		void highShelf (double hz, double gainDb, double sr);
	};
	struct Weighting
	{
		Biquad hp, shelf;
		double run (double x) { return shelf.run (hp.run (x)); }
		void clear () { hp.clear (); shelf.clear (); }
	};

	static constexpr int kSub = 16;
	double sr_ = 48000.0;
	Params p_;
	Weighting wIn_, wKey_;
	double msIn_ = 0.0, msKey_ = 0.0;
	double cIn_ = 0.0, cKey_ = 0.0; // 二乗平均の係数(1 サンプルあたり)
	double fast_ = -200.0;          // 速い包絡(dB)
	double slow1_ = 0.0, slow2_ = 0.0; // 遅い包絡(二乗平均、2 段)
	bool primed_ = false;           // 最初の声で包絡を合わせたか
	double gainDb_ = 0.0;           // 補正量(dB)
	double appliedLin_ = 1.0;       // 今かけているゲイン(倍率、バイパス込み)
	double bypassMix_ = 0.0;        // 1 = バイパス(20ms で切り替え)
	double targetEff_ = kSpecTarget.def;
	int subPos_ = 0;
};

} // namespace Leveler
