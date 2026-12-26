// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "fft.h"

#include <cstdint>
#include <vector>

namespace AutoAdapt {

//------------------------------------------------------------------------------
// 伴奏からのキー推定(12 音の強さと低音の、学習した型との照合)
//  1. 左右の平均を約 0.17 秒(48kHz で 8192 点)ごと、半分ずつ重ねてハン窓で FFT
//  2. スペクトルの山だけを拾い、山の頂点を前後のビンから補間して周波数を出す(低い音はビンの幅が半音より広いため)
//     曲全体の音の高さのずれ(A = 440Hz からの ±50 セント)も測りながら引く
//  3. 2 種類の 12 音の強さを作り、区間ごとに合計 1 にそろえて足し合わせる。小さい区間(-55dBFS 未満)は数えない
//     - 全体(55Hz〜2kHz): 振幅の平方根
//     - 低音(50〜260Hz): 振幅。ベースは和音の根音を示すので、全体とは分けて見る
//  4. それぞれの平方根と、学習した型(メジャー / マイナー × 全体 / 低音)との積を 24 キーで比べる
//  5. 確信度: 4 の値を確率に直し、1 位のキーとその平行調の分を足したもの(0〜1)。長く聴くほど上がる。
//     さらに、低音が 0.4 秒以上続いた種類が 3 つ未満なら下げる(1 つ: 0、2 つ: 半分)。
//     和音が 1〜2 個しか出ていないイントロでは、その和音そのもののキーと区別できないため
//------------------------------------------------------------------------------
class KeyDetector
{
public:
	struct Result
	{
		bool valid = false;
		int tonic = 0;      // 0 = C 〜 11 = B
		int mode = 0;       // 0 = メジャー、1 = マイナー
		double confidence = 0.0; // 0〜1
		int roots = 0;           // 出てきた低音の種類(0.4 秒以上続いたもの)
	};

	void prepare (double sampleRate);
	void reset ();              // 集めた分を捨てる
	void push (float x);        // 1 サンプル(左右の平均)
	double activeSeconds () const { return activeSec_; } // 数えた(音のある)区間の長さ
	Result result () const;     // 今まで集めた分で推定

	// 使う音が同じキー(同じキーか平行調)か。受け手(Tune・Harmony)の結果は変わらない
	static bool sameScale (int tonicA, int modeA, int tonicB, int modeB)
	{
		const int a = modeA == 0 ? tonicA : (tonicA + 3) % 12, b = modeB == 0 ? tonicB : (tonicB + 3) % 12;
		return a == b;
	}

private:
	void analyzeFrame ();

	double sr_ = 48000.0;
	int size_ = 8192;            // FFT の長さ(約 0.17 秒になるよう、サンプルレートで変える)
	Madoi::FFT fft_;
	std::vector<float> buf_, win_, re_, im_;
	int pos_ = 0, fill_ = 0;
	double tuneRe_ = 0.0, tuneIm_ = 0.0; // 音の高さのずれ(半音を 1 周とした向きの和)
	double chroma_[12] = {}; // 全体の 12 音の強さ
	double bass_[12] = {};   // 低音の 12 音の強さ
	double activeSec_ = 0.0;
	double bassSec_[12] = {}; // 低域でいちばん強い音名だった時間(和音がいくつ出てきたかの目安)
};

} // namespace AutoAdapt
