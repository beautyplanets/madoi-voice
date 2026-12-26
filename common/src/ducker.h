// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "paramspec.h"

#include <algorithm>
#include <cmath>

namespace Madoi {

//------------------------------------------------------------------------------
// 歌っている間だけ、ウェット(残響・繰り返し)を下げる(Reverb と Delay で共通)
//  判定: 乾いた声(入力)の振幅を追い(立ち上がり 1ms、戻り 15ms)、しきい値を超えたら「歌っている」
//        しきい値は敏感さ 0% で -20dBFS、50% で -40dBFS、100% で -60dBFS。下回るのはしきい値 − 6dB
//        息継ぎ・子音の切れ目で細かく切り替わらないよう、下回ってから 80ms は「歌っている」のまま(語尾の響きを早く戻すため短め)
//  下げ方: 歌っている間はウェットを 12dB × 量(%)下げる。下げるときは 10ms、戻すときは「戻り」の時間で戻す
//          (戻りの時間でおよそ 95% 戻る。dB で動かすので段差が聞こえにくい)
//  先読みはしない(遅延を増やさない)。量 0% では利得はぴったり 1(既存の音のまま)
//------------------------------------------------------------------------------
static constexpr ParamSpec kSpecDuckAmount {0.0, 100.0, 0.0, false};
static constexpr ParamSpec kSpecDuckSens {0.0, 100.0, 50.0, false};
static constexpr ParamSpec kSpecDuckRelease {50.0, 2000.0, 300.0, true};
static constexpr double kDuckMaxDb = 12.0;

class Ducker
{
public:
	void prepare (double sampleRate)
	{
		sr_ = sampleRate;
		aEnvAtt_ = coef (0.001);
		aEnvRel_ = coef (0.015);
		aDown_ = coef (0.010);
		hold_ = static_cast<int> (0.080 * sr_);
		reset ();
	}
	void reset ()
	{
		env_ = 0.0;
		gainDb_ = 0.0;
		holdLeft_ = 0;
		singing_ = false;
	}
	// amount 0〜100(%)、sens 0〜100(%)、releaseMs 50〜2000
	void setParams (double amount, double sens, double releaseMs)
	{
		amountDb_ = kDuckMaxDb * std::clamp (amount, 0.0, 100.0) / 100.0;
		const double thr = -20.0 - 0.4 * std::clamp (sens, 0.0, 100.0);
		onLin_ = std::pow (10.0, thr / 20.0);
		offLin_ = std::pow (10.0, (thr - 6.0) / 20.0);
		aUp_ = coef (std::max (0.05, releaseMs * 0.001) / 3.0);
	}
	// 1 サンプル。x = 乾いた声(左右の平均)。返り値はウェットにかける利得
	double tick (double x)
	{
		const double a = std::fabs (x);
		env_ += (a - env_) * (a > env_ ? aEnvAtt_ : aEnvRel_);
		if (env_ > onLin_)
		{
			singing_ = true;
			holdLeft_ = hold_;
		}
		else if (env_ < offLin_ && singing_ && --holdLeft_ <= 0)
			singing_ = false;
		if (amountDb_ <= 0.0 && gainDb_ == 0.0)
			return 1.0; // 量 0%: 何もしない
		const double goal = singing_ ? -amountDb_ : 0.0;
		gainDb_ += (goal - gainDb_) * (goal < gainDb_ ? aDown_ : aUp_);
		if (goal == 0.0 && gainDb_ > -0.01)
			gainDb_ = 0.0;
		return gainDb_ == 0.0 ? 1.0 : std::pow (10.0, gainDb_ / 20.0);
	}
	double duckDb () const { return -gainDb_; } // 今下げている量(正)
	bool singing () const { return singing_; }

private:
	double coef (double sec) const { return 1.0 - std::exp (-1.0 / (sec * sr_)); }

	double sr_ = 48000.0;
	double env_ = 0.0, gainDb_ = 0.0, amountDb_ = 0.0, onLin_ = 0.01, offLin_ = 0.005;
	double aEnvAtt_ = 0.0, aEnvRel_ = 0.0, aDown_ = 0.0, aUp_ = 0.0;
	int hold_ = 9600, holdLeft_ = 0;
	bool singing_ = false;
};

} // namespace Madoi
