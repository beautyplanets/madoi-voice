// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: YIN で音程を測り、TD-PSOLA で音程を動かす
// 参照元: A. de Cheveigné, H. Kawahara, "YIN, a fundamental frequency estimator for speech and music", J. Acoust. Soc. Am. 111(4), 1917-1930, 2002 / E. Moulines, F. Charpentier, "Pitch-synchronous waveform processing techniques for text-to-speech synthesis using diphones", Speech Communication 9(5-6), 453-467, 1990
#pragma once

#include "pitchmarks.h"
#include "plugids.h"

#include <cstdint>
#include <vector>

namespace Shift {

struct Params
{
	double semitones = 12.0;  // 半音 + セント/100
	double formant = 0.0;     // 0〜1
	double mix = 1.0;         // 0〜1
	double sensitivity = kSpecSens.def;
	bool bypass = false;
};

struct Meter
{
	float inNote = 0.0f;  // 無声なら 0
	float outNote = 0.0f;
};

//------------------------------------------------------------------------------
// ピッチシフター(TD-PSOLA、遅延 約 22ms)
//  1. 検出: Tune::PitchTracker(約 10ms ごと)。オクターブの読み違え対策つき
//  2. 分析の印: 声の 1 周期ごとに印を付ける。前の印 + 周期 の前後 ±1/4 周期で、
//     低域通過した波形のいちばん大きい所に置く(声の脈の位置にそろう)。無声の間は 5ms 間隔
//     音程の検出が短く途切れても、波形が前の周期とよく似ている間は印を続ける。
//     声の出だしは、短い窓(約 2 周期)で先に周期を見つける。検出が決まってから、まだ出力していない所までさかのぼって印を付け直す
//  3. 合成: 出力側の印を「分析の周期 ÷ 音程の倍率」の間隔で並べ、それぞれに、
//     時刻がいちばん近い分析の印を中心とした 1 粒(ハン窓、長さ = 2 × 短い方の周期)を重ねる
//     - 粒の中の波形をそのまま使うので、声の性格(フォルマント)は元のまま
//     - フォルマントを追従させるときは、粒を(倍率 ^ 追従の割合)で縮め / 伸ばして読む
//     - 上げるときは、2 つの分析の印の間に置く粒を、両隣の周期を混ぜて作る(元の高さの濁りを減らす)
//  4. 粒ごとに直流を抜き、大きさを元の 1 周期の強さに合わせる(Tune::Grain)
//  無声の間は倍率 1 と同じ(印の間隔のまま重ね合わせる = 元の音)
//------------------------------------------------------------------------------
class Dsp
{
public:
	void prepare (double sampleRate, int maxChannels);
	void reset ();
	void setParams (const Params& p);
	int latencySamples () const { return latency_; }

	template <typename T>
	void process (T* const* in, T* const* out, int numChannels, int numSamples, Meter& m);

private:
	void synthesize (int64_t upTo);
	float inAt (int ch, double pos) const;

	double sr_ = 48000.0;
	Params p_;
	Tune::PitchTracker tracker_;
	int maxCh_ = 2;
	int latency_ = 0;
	std::vector<std::vector<float>> in_, ola_;
	uint32_t mask_ = 0;
	int64_t now_ = 0;       // 次に書く入力の通し番号

	Tune::PitchMarks marks_; // 分析の印
	std::vector<Tune::Grain> grains_; // チャンネルごと
	double nextSynth_ = 0.0; // 次の合成の印(入力の時刻で)
	double ratio_ = 0.5;     // 今の音程の倍率
	double formantRatio_ = 1.0;
	double wet_ = 1.0;
	double dryMix_ = 0.0;
	bool voiced_ = false;
	double inNote_ = 0.0;
};

} // namespace Shift
