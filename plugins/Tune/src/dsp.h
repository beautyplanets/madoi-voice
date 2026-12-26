// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: YIN で音程を測り、遅延線の読む速さを変えて音程を動かす(波形の似た所で周期の整数倍だけ跳ぶ)
// 参照元: A. de Cheveigné, H. Kawahara, "YIN, a fundamental frequency estimator for speech and music", J. Acoust. Soc. Am. 111(4), 1917-1930, 2002。オクターブ誤りの対策と音程を動かす処理は独自実装
#pragma once

#include "notecenter.h"
#include "pitchtrack.h"
#include "plugids.h"

#include <cstdint>
#include <vector>

namespace Tune {

struct Params
{
	int key = 0;           // 0 = C 〜 11 = B
	int scale = 0;         // kScaleChromatic など
	double retuneMs = kSpecRetune.def;
	double amount = kSpecAmount.def; // %
	double refHz = kSpecRef.def;     // A4
	double sensitivity = kSpecSens.def;
	bool bypass = false;
};

// 1 ブロック分の計測値(画面用)
struct Meter
{
	bool voiced = false;
	float inNote = 0.0f;   // 入力の音程(MIDI ノート番号、小数あり)
	float outNote = 0.0f;  // 直した後の音程
	float target = 0.0f;   // 寄せる先の音
	float cents = 0.0f;    // 今の補正量(セント)
};

//------------------------------------------------------------------------------
// ピッチコレクター
//  検出: PitchTracker(約 10ms ごと)
//  寄せる先: 今の音程にいちばん近い、スケール内の音。境目では 15 セントのヒステリシス(行ったり来たりしない)
//  補正量: (寄せる先 − 今の音程)× 強さ。寄せる速さの時定数でなめらかに(0 ms ならすぐ = ケロケロ)
//          無声の間は 0 へ戻す
//  音程を変える処理: 遅延線を補正量に応じた速さで読み(リサンプル)、
//          読む位置が範囲を外れたら、周期の整数倍だけ跳ぶ(跳ぶ先は ±15% の範囲で波形がいちばん似た所)。
//          跳ぶときは 2 つの読み位置をクロスフェード(1 周期、最短 2ms)
//  遅延: 約 11ms(読み位置は 2〜20ms の範囲で動く)
//  補正量は小さい(±1 半音程度)前提。フォルマントも一緒に動くが、この範囲なら目立たない
//------------------------------------------------------------------------------
class Dsp
{
public:
	void prepare (double sampleRate, int maxChannels);
	void reset ();
	void setParams (const Params& p);
	// 書き込んだ後に読むので、読み位置 1 が今の入力。遅延は中央の読み位置より 1 少ない
	int latencySamples () const { return static_cast<int> (centerDelay_) - 1; }

	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m);

private:
	void onDetect ();
	double readAt (int ch, double delay) const;
	double similarity (double d1, double d2, int len) const;

	double sr_ = 48000.0;
	Params p_;
	PitchTracker tracker_;
	int maxCh_ = 2;
	std::vector<std::vector<float>> buf_;
	std::vector<float> mono_;
	uint32_t mask_ = 0, writePos_ = 0;

	// 読み位置
	double delay_ = 0.0;     // 今の読み位置(サンプル)
	double xDelay_ = 0.0;    // 跳んだ先(クロスフェード中)
	int xLeft_ = 0, xLen_ = 0;
	double minDelay_ = 0.0, maxDelay_ = 0.0, centerDelay_ = 0.0, minJump_ = 0.0;
	double period_ = 0.0;    // 最後に検出した周期(サンプル)

	// 補正
	bool voiced_ = false;
	NoteCenter center_; // 音の中心(寄せる先はこれで選ぶ)
	double inNote_ = 0.0, target_ = -1.0;
	double corr_ = 0.0;      // 目標の補正量(半音、ホップごと)
	double corrSmooth_ = 0.0;// なめらかにした補正量(半音、サンプルごと)
	double ratio_ = 1.0;
};

} // namespace Tune
