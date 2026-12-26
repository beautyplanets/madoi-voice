// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: 低域と声の帯域のパワーの比と、低域の急な立ち上がりで吹かれを検出し、先読みして低域シェルフで下げる
// 参照元: 特定の文献は無く、一般的な手法に基づく独自実装
#pragma once

#include "plugids.h"

#include <vector>

namespace DePlosive {

struct Params
{
	double strength = kSpecStrength.def; // %
	double sens = kSpecSens.def;         // %
	bool listen = false;
	bool bypass = false;
};

// 1 ブロックの結果(画面用)。ブロックの間の最大
struct Meter
{
	float reduceDb = 0.0f; // 今下げている量(正の値)
	bool detect = false;
	float lowDb = -200.0f;
	float midDb = -200.0f;
	float threshDb = -200.0f;
};

//------------------------------------------------------------------------------
// 破裂音の低域の抑制。先読み 8ms(本体の音を 8ms 遅らせ、検出は遅らせる前の音で行う)
//  検出から減衰が効くまで(約 3ms + 利得の立ち上がり)の間に吹かれの頭が来ないよう、先読みで前倒しする
//  検出(入力は左右の平均)
//   - 低域 = 20Hz〜120Hz(2 次)、声の帯域 = 300Hz〜3kHz。それぞれのパワーを追う(立ち上がり 0.5ms、戻り 15ms)
//     低域の上限を 180Hz より下げたのは、男声の基本周波数(90〜180Hz)で発動しないため
//   - 低域の「ゆっくりした平均」(60ms)も追い、それより「急に」大きくなったかを見る
//   - ふだんの声の比率(低域 − 声の帯域、dB)の高めの所を、検出していない声の区間で追う(上げ 0.25 秒、下げ 4 秒)。
//     風(70Hz 以下が中心の音)の間は追わない
//   - 発動: 低域 > 下限 かつ 低域 − ゆっくりした平均 > 立ち上がりのしきい値
//           かつ 低域 − 声の帯域 > ふだんの比率 + 比率のしきい値
//   - さらに、70Hz 以下が 90〜250Hz より(2dB 引いて)大きいこと。声は基本周波数より下にほとんど音がないが、
//     吹かれは 20〜80Hz が中心。ただし比率がしきい値を 4.5dB 以上超えたときは、この確認を 8dB まで甘くする
//     (70Hz 以下の帯域は反応が遅いので、強い吹かれの頭を逃さないように)
//   - 発動したら最短 50ms、比率の条件が(3dB 甘くして)続くか風が続く間は最長 150ms まで下げ続ける
//   - 急な立ち上がりで発動してから 0.4 秒の間は、続く風なら急な立ち上がりがなくても発動する(母音の後の 2 度目の風)
//  抑制
//   - 130Hz の低域シェルフ(Q 0.707)の利得を動かす。80Hz 以下でほぼ最大、300Hz では最大の約 5%(dB で)
//     利得 0dB のときは入力をそのまま出す(通常の区間の音は変えない)
//   - 利得は 2 段の平滑で変える(下げるとき 0.7ms×2、戻すとき 15ms×2)。角が丸まるのでクリックが出にくい
//     状態変数フィルタなので、係数を毎サンプル変えても雑音が出ない
//  左右は同じ量だけ下げる
//------------------------------------------------------------------------------
class Dsp
{
public:
	static constexpr int kMaxChannels = 2;

	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p) { p_ = p; }
	int latencySamples () const { return delay_; }

	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m);

	// 試験用
	bool detecting () const { return active_; }
	double reductionDb () const { return -gainDb_; }
	double lowPower () const { return lowFast_; }
	double midPower () const { return midFast_; }
	double slowPower () const { return lowSlow_; }
	double refRatioDb () const { return refRatioDb_; }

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
	static Biquad lowpass (double fc, double q, double sr);
	static Biquad highpass (double fc, double q, double sr);

	void decide ();
	void updateShelf ();

	double sr_ = 48000.0;
	Params p_;

	// 検出
	Biquad lowHp_, lowLp_, midHp_, midLp_, subLp_, upHp_, upLp_;
	double lowFast_ = 0, midFast_ = 0, lowSlow_ = 0, subFast_ = 0, upFast_ = 0;
	double aAtt_ = 0, aRel_ = 0, aSlow_ = 0, aRefUp_ = 0, aRefDown_ = 0;
	double refRatioDb_ = 0.0; // ふだんの声の比率(高めの所)
	bool active_ = false;
	double activeTime_ = 0.0;
	double sinceRise_ = 1.0; // 急な立ち上がりで発動してからの時間(秒)
	int decimate_ = 0;
	double threshDb_ = -200.0;

	// 抑制(状態変数フィルタの低域シェルフ)
	double gainDb_ = 0.0; // 0 以下
	double gainSm_ = 0.0; // 平滑の 1 段目
	double aGainAtt_ = 0, aGainRel_ = 0;
	double shelfTan_ = 0, shelfK_ = 1.0 / 0.7071;
	double a1_ = 0, a2_ = 0, a3_ = 0, m1_ = 0, m2_ = 0;
	double appliedGainDb_ = 1.0; // 係数を計算した利得(違えば計算し直す)
	double ic1_[kMaxChannels] = {}, ic2_[kMaxChannels] = {};

	// 先読み: 本体の音を delay_ サンプル遅らせ、検出は遅らせる前の音で行う
	int delay_ = 384;
	std::vector<float> line_[kMaxChannels];
	std::vector<float> lowLine_; // 「検出する低域だけを聞く」用(同じだけ遅らせる)
	int linePos_ = 0;
};

} // namespace DePlosive
