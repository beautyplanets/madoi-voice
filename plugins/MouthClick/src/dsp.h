// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: 2.5kHz 以上のパワーの急な立ち上がりと短さでクリックを検出し、その区間だけ音量を下げる
// 参照元: 特定の文献は無く、一般的な手法に基づく独自実装
#pragma once

#include "plugids.h"

#include <vector>

namespace MouthClick {

struct Params
{
	double sens = kSpecSens.def;     // %
	double amount = kSpecAmount.def; // %
	int mode = kModeSong;
	bool listen = false;
	bool bypass = false;
};

// 1 ブロックの結果(画面用)
struct Meter
{
	bool repairing = false;
	float highDb = -200.0f;
	float threshDb = -200.0f;
};

//------------------------------------------------------------------------------
// 口のクリック音の減衰。本体の音を先読みのぶん遅らせ、検出は遅らせる前の音で行う
//  先読み: Talk 10ms(配信優先)、Song 40ms(収録優先)。モードを変えると遅延線を作り直す(一瞬途切れる)
//  検出(入力は左右の平均)
//   - 2.5kHz 以上(2 次の高域通過を 2 回)のパワーを速く追う(立ち上がり 0.1ms、戻り 0.7ms)
//   - ふだんの大きさ = 静かな所の大きさ(2ms でならした値を、下がるときは 80ms、上がるときは 400ms で追う。
//     山の間とクリックの間は止める。長く続く音の間は 50ms で追い、続く音に合わせる)
//   - 発動: ふだんより「しきい値」以上大きい(敏感さ 0% で 26dB、50% で 14dB、67% 以上で 10dB)、-70dBFS より大きい、
//           「しきい値 − 8dB」(9dB 以上)を超えてから 3ms 以内に発動の大きさに届いた(急な立ち上がり)、
//           その前 5ms は「しきい値 − 4dB」(12dB 以上)を超えていない(続く雑音で発動しない)
//   - 静かな所だけ: クリックの前の声の帯域(300Hz〜3kHz)の最近の最大(毎秒 150dB で下がる)が、声の大きさの目安
//     (大きい所を追う。上げ 50ms、下げ 3 秒)より 21dB 以上小さい。声が止まってすぐ(子音の前の短い間)は触らない
//     (歌っている最中・話している最中の子音を守る)
//   - 山のいちばん高い所が、直前の 2.5kHz 以上の平均(10ms)より 9dB 以上大きい(息の雑音のゆらぎで発動しない)
//   - 終わり: 「しきい値 − 8dB」より小さい状態が 2ms 続いた所。続けてまた山が来たら同じクリックとして延ばす
//   - 30ms を超えて続くもの(サ行・息・雑音)はクリックではないので触らない
//  子音のアタックの除外: 終わってから見える所まで(最大 16ms、Song は 6ms 以上、Talk は 1ms 以上)の声の帯域が、
//        クリックの前より 6dB 以上上がった(母音が始まった)、または声が続いているなら触らない。
//        確かめてから、区間の頭より前から下げ始める。先読みの中に収まらない長いクリックは触らない
//        (Song は約 30ms まで、Talk は約 7ms まで)
//  減衰: クリックの区間だけ利得を下げる(深さ 100% で 48dB、途中は dB で比例)。
//        前後に余弦のフェード(Talk 1ms、Song 2ms)を付け、波形は作り替えない。左右は同じだけ下げる
//------------------------------------------------------------------------------
class Dsp
{
public:
	static constexpr int kMaxChannels = 2;

	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p) { p_ = p; }
	int latencySamples () const { return delay_; }
	int mode () const { return mode_; }
	void setMode (int mode); // 違えば作り直す
	int repairs () const { return repairs_; }  // 減衰した回数(累計)
	int skipped () const { return skipped_; }  // 子音のアタックとみなした回数(累計)
	// 試験用
	double highPower () const { return fast_; }
	double backgroundPower () const { return bg_; }
	int state () const { return static_cast<int> (state_); }

	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m);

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

	// 下げる区間(入力の通し番号)。[a, a + fade) で下げ始め、[b, b + fade) で戻す
	struct Event
	{
		long long a = 0, b = 0;
	};

	void detect (double x);
	void decide ();
	bool quiet () const;
	void pushEvent (long long a, long long b);
	float hist (int c, long long n) const { return ring_[c][static_cast<size_t> (n & ringMask_)]; }
	long long outPos () const { return pos_ - delay_; } // 今出している音の通し番号

	double sr_ = 48000.0;
	Params p_;
	int numCh_ = 1;
	int mode_ = kModeSong;

	// 遅延(先読み)と過去の音
	int delay_ = 1200;
	std::vector<float> ring_[kMaxChannels];
	long long ringMask_ = 0;
	long long pos_ = 0; // 次に入る入力の通し番号

	// 検出
	Biquad hp1_, hp2_, midHp_, midLp_;
	double fast_ = 0, fastSm_ = 0, bg_ = 1e-6, mid_ = 0, midSlow_ = 0, voiceRef_ = 0, midFloor_ = 1e-6;
	double aFastAtt_ = 0, aFastRel_ = 0, aBgDown_ = 0, aBgUp_ = 0, aBgLong_ = 0, aFastSm_ = 0, aMid_ = 0, aMidSlow_ = 0, aVoiceUp_ = 0, aVoiceDown_ = 0, aFloorDown_ = 0, aFloorUp_ = 0;
	enum State
	{
		kIdle,
		kInClick,
		kWaiting, // 終わった。直後に母音が来ないか見ている
		kLong,    // 長すぎた。戻るのを待つ
	};
	State state_ = kIdle;
	bool above_ = false;        // 「しきい値 − 8dB」を超えている
	bool isoAbove_ = false;     // 「しきい値 − 4dB」を超えている(前が静かかを見る用)
	long long runStart_ = 0;    // 超え始めた所
	long long lastAbove_ = -1000000; // 前の山が最後に超えていた所
	long long gapBefore_ = 0;   // 今の山の前の静かな長さ
	long long clickStart_ = 0, clickEnd_ = 0;
	int below_ = 0;
	double midPre_ = 0, midAtRun_ = 0;
	double midHold_ = 0, holdAtRun_ = 0, holdDecay_ = 1.0;      // 声の帯域の最近の最大(ゆっくり下がる)
	double highAvg_ = 0, aHighAvg_ = 0, highPre_ = 0, highPeak_ = 0; // 2.5kHz 以上の平均、山の直前の平均、山の最大
	double threshDb_ = -200.0;
	int repairs_ = 0, skipped_ = 0;

	// 減衰(出力側)
	static constexpr int kMaxEvents = 8;
	Event events_[kMaxEvents];
	int evHead_ = 0, evCount_ = 0;
	double activeSm_ = 0.0; // バイパスの切り替えをなめらかに
	double aActive_ = 0.0;
	int fade_ = 96;

	// 時間(サンプル)
	int margin_ = 48, guard_ = 96, maxClick_ = 960, isolation_ = 240, riseMax_ = 144, afterMax_ = 768, minAfter_ = 288, ctx_ = 480,
	    preRoll_ = 24;
};

} // namespace MouthClick
