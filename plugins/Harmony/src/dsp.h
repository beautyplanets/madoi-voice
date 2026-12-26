// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: YIN で音程を測り、TD-PSOLA で、スケールに合わせて動かした声を作る
// 参照元: A. de Cheveigné, H. Kawahara, "YIN, a fundamental frequency estimator for speech and music", J. Acoust. Soc. Am. 111(4), 1917-1930, 2002 / E. Moulines, F. Charpentier, "Pitch-synchronous waveform processing techniques for text-to-speech synthesis using diphones", Speech Communication 9(5-6), 453-467, 1990。スケールに合わせた音程の決め方は独自実装
#pragma once

#include "notecenter.h"
#include "pitchmarks.h"
#include "plugids.h"

#include <cstdint>
#include <deque>
#include <vector>

namespace Harmony {

struct VoiceParams
{
	int interval = kIntervalOff;
	double levelDb = kSpecLevel1.def;
	double pan = 0.0; // -1〜1
};

struct Params
{
	int key = 0;
	int scale = kScaleMajor;
	VoiceParams voice[kVoices];
	double dryDb = 0.0;
	double formant = 0.0;  // 0〜1
	double humanize = 0.3; // 0〜1
	double sensitivity = kSpecSens.def;
	double windowMs = kSpecWindow.def; // = 遅延
	bool keyValid = true; // false: キーが未判定(ハモりを出さない)
	bool bypass = false;
};

struct Meter
{
	float inNote = 0.0f;            // 無声なら 0
	float voiceNote[kVoices] = {};  // オフ・無声なら 0
};

//------------------------------------------------------------------------------
// ハーモナイザー(TD-PSOLA、遅延 = Window 10〜80ms)
//  1. 検出: Tune::PitchTracker(約 10ms ごと)。分析の印の置き方は MadoiShift と同じ
//     (声の 1 周期ごと、低域通過した波形のいちばん大きい所)
//  2. ハモりの音程: 歌っている音の中心(直近 180ms の平均。ビブラートで選ぶ音が変わらない)に近いスケールの音(0.7 半音までは前の音のまま = 境目でばたつかない)から、
//     スケールの中で段数だけ動いた音までの半音数を求め、その倍率を「歌っている実際の音程」に掛ける。
//     ビブラートやしゃくりは、ハモりにもそのまま付く。倍率の変化は 15ms でなめらかに
//  3. 合成: 声ごとに、出力側の印を「分析の周期 ÷ 倍率」の間隔で並べ、近い分析の印を中心に 1 粒ずつ重ねる。
//     上げるときは、両隣の周期を混ぜて粒を作る(MadoiShift と同じ)。
//     無声(子音・息)の所は、ハモりの声には何も重ねない(サ行が二重にならない)
//  4. 人間らしさ: 声ごとに、遅れ(人間らしさ × 12〜20ms)と、ゆっくりした音程の揺れ(最大 ±8 セント)を付ける
//  5. 出力 = 元の声(遅延をそろえる)× 元の声の大きさ + 各ハモり × 大きさ を左右に振ったもの
//  入力は左右の平均で調べ、ハモりも左右の平均から作る
//  Window(遅延)
//   - 出力は「今 − Window」の時刻の音。長いほど、低い声でも粒を作るのに必要な先の波形がそろい、
//     音程の検出結果(検出の窓の中心 = 約 16ms 前の音程)を、その音の時刻に合わせて使える(短いと少し遅れて効く)
//   - 変えたときは 5ms で音を消し、遅延を切り替えて 5ms で戻す(その間は音が一瞬途切れる)
//  キーが未判定(keyValid = false)の間は、ハモりを 20ms で消す。決まったら出す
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

	// 歌っている音(MIDI)から、ハモりの声の音までの半音数(画面と試験用)
	static double harmonySemitones (double inNote, int key, int scale, int interval, double& anchor);

private:
	struct Voice
	{
		double ratio = 1.0;      // 今の倍率(なめらか)
		double ratioTarget = 1.0;
		double anchor = -1.0;    // 前に選んだスケールの音(MIDI)
		double nextSynth = 0.0;  // 次の合成の印(入力の時刻で)
		std::vector<float> ola;  // 重ね合わせ(モノラル)
		Tune::Grain grain;       // 粒の直流抜きと大きさ合わせ
		std::vector<float> delay;// 人間らしさの遅れ
		uint32_t delayPos = 0;
		double detune = 0.0, detuneTarget = 0.0; // セント
		double gain = 0.0;       // 大きさ(なめらか)
		double note = 0.0;       // 表示用
		uint32_t rng = 1;
	};
	struct Pending // 音程の検出結果(その音の時刻になったら使う)
	{
		int64_t at;
		bool voiced;
		double inNote;
		double ratio[kVoices];
		double note[kVoices];
	};
	void pushPending (int64_t at, bool voiced, double hz);
	void switchLatency (int latency);
	void synthesize (Voice& v, int64_t upTo);
	float monoAt (double pos) const;

	double sr_ = 48000.0;
	Params p_;
	Tune::PitchTracker tracker_;
	int maxCh_ = 2;
	int latency_ = 0;
	std::vector<std::vector<float>> dry_; // 元の声(遅延をそろえる)
	std::vector<float> mono_;
	uint32_t mask_ = 0, delayMask_ = 0;
	int64_t now_ = 0;
	Tune::PitchMarks marks_; // 分析の印
	Tune::NoteCenter center_; // 歌っている音の中心(ハモりの度数はこれで選ぶ)
	Voice voices_[kVoices];
	double dryGain_ = 1.0;
	bool voiced_ = false;
	double inNote_ = 0.0;
	int64_t detuneTimer_ = 0;
	std::deque<Pending> pending_;
	bool appliedVoiced_ = false;
	// 遅延の切り替え
	int wantLatency_ = 0;
	double fade_ = 1.0; // 出力に掛ける(切り替えの前後で 0 へ / 1 へ)
	int keyStamp_ = -1; // キーが変わったら anchor を選び直す
};

} // namespace Harmony
