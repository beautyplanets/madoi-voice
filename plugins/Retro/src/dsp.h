// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: RBJ の双二次フィルタ、非対称のソフトクリップ、オールパス 2 系統によるヒルベルト変換(90° の位相差)
// 参照元: R. Bristow-Johnson, "Audio EQ Cookbook" / 位相差オールパスの係数は O. Niemitalo が "Hilbert transform" で公開した値
#pragma once

#include "plugids.h"


namespace Retro {

struct Params
{
	double bass = kSpecBass.def, bassFreq = kSpecBassFreq.def;
	double harsh = kSpecHarsh.def, harshFreq = kSpecHarshFreq.def;
	double warmth = kSpecWarmth.def;
	double soft = kSpecSoft.def;
	double width = kSpecWidth.def;
	double mix = kSpecMix.def;
	bool bypass = false;
};

// 双二次フィルタ(RBJ)。処理と画面で共用
struct Biquad
{
	double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
	static Biquad lowShelf (double hz, double db, double sr);
	static Biquad peak (double hz, double db, double q, double sr);
	static Biquad lowPass (double hz, double q, double sr);
	static Biquad highPass (double hz, double q, double sr);
	double magnitudeDb (double hz, double sr) const;
};

// 画面用: 音色の EQ の合計(低音・耳あたり・やわらかさ)の dB
double toneResponseDb (const Params& p, double hz, double sr);

//------------------------------------------------------------------------------
// レトロ音源エンハンサー(遅延なし)
//  1. 低音(低域シェルフ)、耳あたり(ベル)で音色を整える
//  2. 温かみ: 少し非対称なやわらかい歪み(小さい音はそのまま、大きい音ほど丸まり、偶数倍音が出る)
//  3. やわらかさ: 2 次のローパスで高域の角を取る(当時の出力回路のような丸み)
//  4. 広がり: 中央の音を 90° 位相をずらしたもの(ヒルベルト変換、オールパス 2 系統)を左右に逆向きで足す。
//     左右の音量はどの周波数でも同じ(音程によって左右に寄らない)、左右を足すと消えるのでモノラルでも音色が変わらない。
//     広げるときは出力全体に同じオールパスがかかる(周波数特性は平ら。ただし矩形波はピークが上がる)
//  5. 最後に安全のためのソフトクリップ(-6dBFS 以下は素通し、-0.3dBFS を超えない)
//------------------------------------------------------------------------------
class Dsp
{
public:
	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p);

	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples);

private:
	struct State
	{
		double z1 = 0, z2 = 0;
		double run (const Biquad& f, double x)
		{
			const double y = f.b0 * x + z1;
			z1 = f.b1 * x - f.a1 * y + z2;
			z2 = f.b2 * x - f.a2 * y;
			return y;
		}
	};
	static constexpr int kMaxCh = 2;

	double sr_ = 48000.0;
	Params p_;
	Biquad shelf_, bell_, lp_;
	bool lpOn_ = true;
	State shelfS_[kMaxCh], bellS_[kMaxCh], lpS_[kMaxCh];
	double dc_[kMaxCh] {}, dcIn_[kMaxCh] {}, dcCoef_ = 0.999;
	double drive_ = 1.0, bias_ = 0.0, satNorm_ = 1.0, satOffset_ = 0.0;
	// 90° 位相差のオールパス 2 系統(Olli Niemitalo の係数)。A は 1 サンプル遅らせて使う
	struct AllpassChain
	{
		double x1[4] {}, x2[4] {}, y1[4] {}, y2[4] {};
		double run (const double* c2, double x)
		{
			for (int k = 0; k < 4; ++k)
			{
				const double y = c2[k] * (x + y2[k]) - x2[k];
				x2[k] = x1[k];
				x1[k] = x;
				y2[k] = y1[k];
				y1[k] = y;
				x = y;
			}
			return x;
		}
	};
	AllpassChain apA_[kMaxCh], apB_;
	double apADelay_[kMaxCh] {};
	double apMix_ = 0.0; // オールパスを通した音の割合(広がり 0 なら 0)
	double widthCur_ = 0.0, widthTarget_ = 0.0;
	double mixCur_ = 1.0, mixTarget_ = 1.0, smoothCoef_ = 0.001;
	double bypassMix_ = 0.0, bypassStep_ = 0.0;
};

} // namespace Retro
