// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: カーブを単調な 3 次補間(PCHIP)でつなぎ、ケプストラム法で最小位相 FIR にして、分割畳み込み(overlap-save)でかける。バンドの特性は RBJ の式
// 参照元: F. N. Fritsch, J. Butland, "A method for constructing local monotone piecewise cubic interpolants", SIAM J. Sci. Stat. Comput. 5(2), 300-304, 1984 / R. Bristow-Johnson, "Audio EQ Cookbook"。最小位相化と畳み込みは一般的な手法
#pragma once

#include "curve.h"

#include <vector>

namespace BendEQ {

// サンプルレートに応じた FIR の長さ(48kHz で 8192 タップ。2 のべき乗、最大 32768)
int tapsForSampleRate (double sampleRate);

//------------------------------------------------------------------------------
// カーブ(振幅特性)から最小位相 FIR を作る(ケプストラム法)
//  1. 周波数軸を細かく取り、各点のゲイン(dB)を自然対数の振幅にする
//     20Hz 未満は 20Hz の値、20kHz 超は 20kHz の値で延長する
//  2. 逆 FFT でケプストラムにし、負の時間側を正の時間側へ折り返す(因果的にする)
//  3. FFT → 複素指数 → 逆 FFT で最小位相のインパルス応答を得る
//  4. 先頭 taps 個を取り、末尾 1/8 を半分の Hann 窓で滑らかに 0 に落とす
// 時間のかかる処理なので、音声スレッドからは呼ばないこと。
//------------------------------------------------------------------------------
std::vector<float> designMinimumPhase (const Curve& curve, double sampleRate, int taps);

// FIR の振幅特性(dB)を、指定した周波数ごとに求める(画面の「実際の特性」表示用)
std::vector<float> magnitudeResponseDb (const std::vector<float>& taps, double sampleRate,
                                        const std::vector<double>& hz);

} // namespace BendEQ
