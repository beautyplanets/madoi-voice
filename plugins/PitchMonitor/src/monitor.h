// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: YIN で音程を測り、FFT のスペクトルの山を放物線補間で求める
// 参照元: A. de Cheveigné, H. Kawahara, "YIN, a fundamental frequency estimator for speech and music", J. Acoust. Soc. Am. 111(4), 1917-1930, 2002。山の検出は一般的な手法に基づく独自実装
#pragma once

#include "fft.h"
#include "pitchtrack.h"

#include <cstdint>
#include <vector>

namespace PitchMonitor {

//------------------------------------------------------------------------------
// 音名
//------------------------------------------------------------------------------
struct NoteInfo
{
	double midi = 0.0;  // MIDI の番号(小数あり。A4 = 69)
	int nearest = 0;    // いちばん近い MIDI の番号
	double cents = 0.0; // いちばん近い音からのずれ(-50〜+50)
};
NoteInfo noteOf (double hz, double refA4);
// "A4" / "C#3"(doremi なら "ラ4" / "ド#3")
void noteName (wchar_t* buf, size_t size, int midi, bool doremi);
// オクターブなし("A" / "ラ")
const wchar_t* pitchClassName (int midi, bool doremi);
inline bool isBlackKey (int midi)
{
	const int pc = ((midi % 12) + 12) % 12;
	return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
}

//------------------------------------------------------------------------------
// 音高とスペクトルの解析(画面のスレッドで使う)
//  - 音高: MadoiTune の音程の検出(YIN、70〜1000Hz、約 10ms ごと、オクターブの読み違え対策つき)
//  - スペクトル: 直近 約 0.17 秒(48kHz で 8192 点)をハン窓で FFT。
//    振幅は「その周波数の正弦波の振幅(dBFS)」になるように合わせる
//  - ピーク: 40Hz〜8kHz の山を見つけ、放物線で補間して周波数を細かく出す。
//    強い順に並べ、強い山から 30 セント以内の山は捨てる
//  - 音程の検出がオクターブ下を選んだとき(測った音程の所と 3 倍の所に音が無く、2 倍の所に 25dB 以上強い山がある)は、
//    スペクトルを作るときに 2 倍に直す
//------------------------------------------------------------------------------
class Analyzer
{
public:
	struct Point
	{
		double t = 0.0;         // 時刻(秒)
		float hz = 0.0f;        // 0 = 声(音程のある音)ではない
		float levelDb = -200.0f;
	};
	struct Peak
	{
		double hz = 0.0;
		float db = -200.0f;
	};
	static constexpr int kHistory = 4096; // 約 43 秒分(10.7ms ごと)

	void prepare (double sampleRate);
	void reset ();
	double sampleRate () const { return sr_; }
	void setThresholdDb (double db) { tracker_.setThresholdDb (db); }

	// サンプルを入れる。endTime はこのかたまりの最後のサンプルの時刻(秒)
	void feed (const float* x, int n, double endTime);
	// スペクトルとピークを作り直す。dt は前回からの時間(表示の下がり方に使う)
	void updateSpectrum (double dt, int maxPeaks);

	// 今の音高
	bool voiced () const { return voiced_; }
	double hz () const { return hz_; }
	double levelDb () const { return levelDb_; }
	double lastVoicedHz () const { return lastHz_; }

	// 音高の流れ(古い順に i = 0〜historyCount()-1)
	int historyCount () const { return count_; }
	const Point& history (int i) const { return hist_[(head_ - count_ + i + kHistory) % kHistory]; }

	// スペクトル(表示用。上がるときはすぐ、下がるときは 1 秒に 40dB)
	int binCount () const { return static_cast<int> (display_.size ()); }
	double binHz () const { return sr_ / n_; }
	float binDb (int i) const { return display_[i]; }
	const std::vector<Peak>& peaks () const { return peaks_; }

private:
	double sr_ = 48000.0;
	int n_ = 8192;
	Tune::PitchTracker tracker_;
	Madoi::FFT fft_;
	std::vector<float> ring_, window_, re_, im_, display_, raw_;
	int ringPos_ = 0;
	float norm_ = 1.0f;
	std::vector<Peak> peaks_;

	Point hist_[kHistory];
	int head_ = 0, count_ = 0;
	int sinceSpectrum_ = 0; // 前回スペクトルを作ってから増えた点の数
	bool voiced_ = false;
	double hz_ = 0.0, levelDb_ = -200.0, lastHz_ = 0.0;
};

} // namespace PitchMonitor
