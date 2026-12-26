// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "fft.h"

#include <vector>

namespace Tune {

//------------------------------------------------------------------------------
// 音程の検出(YIN 方式、FFT で計算)
//  入力は 1 サンプルずつ push する。ホップ(約 10ms)ごとに直近の窓(約 32ms)で検出する
//  - 計算は 24kHz 前後に間引いて行う(48kHz なら 2 分の 1)。間引く前に 4kHz の低域通過
//  - 検出範囲 70〜1000Hz
//  - オクターブの読み違え対策(2 倍音が強い声向け):
//     1. 最初の谷(しきい値 0.15 未満)を見つけたあと、2 倍・3 倍の周期の谷も調べ、
//        2 倍の周期の谷がはっきり深い(0.75 倍未満)なら、そちら(1 オクターブ下)を選ぶ
//     2. 直前の音程から 0.6 オクターブ以上離れた結果は、近い候補(半分・1・2・3 倍の周期)が
//        十分深ければそれに置き換える
//     3. それでも 0.6 オクターブ以上跳んだ結果は、3 回続けて同じ所(0.1 オクターブ以内)に出るまで採らない
//     4. 声の出だし(直前が無声)は、2 回続けて同じ所に出るまで無声のまま
//------------------------------------------------------------------------------
class PitchTracker
{
public:
	void prepare (double sampleRate);
	void reset ();

	// 1 サンプル入れる。検出を行ったら true
	bool push (float x);

	bool voiced () const { return voiced_; }
	double hopMs () const { return 1000.0 * hop_ / srD_; } // 検出の間隔
	double hz () const { return hz_; }                 // 有声のときの音程(Hz)
	double periodSamples () const { return period_; }  // 元のサンプルレートでの周期
	double levelDb () const { return levelDb_; }       // 窓のレベル(dBFS)

	void setThresholdDb (double db) { silenceDb_ = db; }

private:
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
	void analyze ();
	int firstDip () const;
	int localMin (double around) const;
	double refine (int t, double& value) const;

	double sr_ = 48000.0, srD_ = 24000.0;
	int decim_ = 2, decimPos_ = 0;
	Biquad lp1_, lp2_;
	int win_ = 768, tMin_ = 24, tMax_ = 343, hop_ = 256, fftN_ = 4096;
	std::vector<float> ring_;
	int ringPos_ = 0, sinceHop_ = 0, filled_ = 0;
	Madoi::FFT fft_;
	std::vector<float> re1_, im1_, re2_, im2_, frame_, cmnd_;
	double silenceDb_ = -50.0;

	bool voiced_ = false;
	double hz_ = 0.0, period_ = 0.0, levelDb_ = -200.0;
	double prevT_ = 0.0;   // 直前に採った周期(間引き後のサンプル)。0 = なし
	double pendT_ = 0.0;   // 跳んだ候補
	int pendCount_ = 0;
};

} // namespace Tune
