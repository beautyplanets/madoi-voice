// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include <d2d1.h>

//------------------------------------------------------------------------------
// 配色(全プラグイン共通)。ここを変えれば全部の見た目が変わる。
// 美星まどいの髪色を元にした 3 色で統一する:
//   ピンク(赤紫、髪の地色 #D77BA1) … 主役。EQ カーブ・操作点・選択中のボタン・ノブの弧・下げ幅
//   青(メッシュ #4750C5)           … スペクトル・背景の色味
//   緑(メッシュ #36A800)           … 実際のフィルタ特性・レベル表示・目標に入っている印
// 背景は青メッシュの色相に寄せた濃い藍色。
// メーターの琥珀・赤とクリップの赤は「危ない」の意味なので、髪色とは別に残す。
//------------------------------------------------------------------------------
namespace Madoi {
namespace Theme {

// 背景・グラフ(青の色相の暗い色)
const D2D1_COLOR_F Background = {0.071f, 0.075f, 0.160f, 1.0f};
const D2D1_COLOR_F PanelBackground = {0.052f, 0.055f, 0.125f, 1.0f};
const D2D1_COLOR_F PlotTop = {0.098f, 0.106f, 0.225f, 1.0f};
const D2D1_COLOR_F PlotBottom = {0.035f, 0.039f, 0.095f, 1.0f};
const D2D1_COLOR_F GridMinor = {0.66f, 0.68f, 1.00f, 0.07f};
const D2D1_COLOR_F GridMajor = {0.66f, 0.68f, 1.00f, 0.16f};
const D2D1_COLOR_F ZeroLine = {0.80f, 0.81f, 1.00f, 0.38f};
const D2D1_COLOR_F Label = {0.86f, 0.86f, 0.95f, 1.0f};
const D2D1_COLOR_F LabelDim = {0.58f, 0.58f, 0.75f, 1.0f};
const D2D1_COLOR_F Cursor = {0.86f, 0.86f, 1.00f, 0.30f};

// スペクトル(処理後 = 主役: 青 / 処理前 = 参考: 薄い藤色)
const D2D1_COLOR_F SpecTop = {0.31f, 0.35f, 0.92f, 0.74f};
const D2D1_COLOR_F SpecBottom = {0.12f, 0.13f, 0.42f, 0.74f};
const D2D1_COLOR_F SpecLine = {0.58f, 0.62f, 1.00f, 1.0f};
const D2D1_COLOR_F InFill = {0.86f, 0.74f, 0.90f, 0.16f};
const D2D1_COLOR_F InLine = {0.92f, 0.80f, 0.94f, 0.50f};

// カーブと操作点(ピンク)
const D2D1_COLOR_F CurveLine = {0.93f, 0.55f, 0.73f, 1.0f};
const D2D1_COLOR_F Point = {0.84f, 0.48f, 0.63f, 1.0f};
const D2D1_COLOR_F PointHot = {1.00f, 0.78f, 0.87f, 1.0f};
const D2D1_COLOR_F PointEdge = {0.24f, 0.06f, 0.14f, 1.0f};
const D2D1_COLOR_F Band = {1.00f, 0.86f, 0.92f, 1.0f};
const D2D1_COLOR_F Response = {0.42f, 0.84f, 0.20f, 0.90f}; // 実際のフィルタ特性など(緑)
const D2D1_COLOR_F Accent = {0.84f, 0.48f, 0.63f, 1.0f};    // 選択中のボタンなど(ピンク)
const D2D1_COLOR_F AccentText = {0.11f, 0.02f, 0.06f, 1.0f};
const D2D1_COLOR_F AccentFill = {0.84f, 0.48f, 0.63f, 0.12f}; // ピンクの薄い塗り(帯域・ニーの範囲など)
const D2D1_COLOR_F AccentEdge = {0.84f, 0.48f, 0.63f, 0.50f}; // その縁

// ボタン・ノブ(青みの灰色)
const D2D1_COLOR_F ButtonFace = {0.140f, 0.148f, 0.300f, 1.0f};
const D2D1_COLOR_F ButtonEdge = {0.320f, 0.336f, 0.580f, 1.0f};
const D2D1_COLOR_F KnobBody = {0.160f, 0.168f, 0.330f, 1.0f};
const D2D1_COLOR_F KnobEdge = {0.360f, 0.376f, 0.620f, 1.0f};
const D2D1_COLOR_F KnobTrack = {0.235f, 0.245f, 0.440f, 1.0f};

// メーター(-6dB まで緑、0dB まで琥珀、それより上は赤)
const D2D1_COLOR_F MeterBack = {0.030f, 0.033f, 0.080f, 1.0f};
const D2D1_COLOR_F MeterLow = {0.33f, 0.76f, 0.12f, 1.0f};
const D2D1_COLOR_F MeterMid = {0.98f, 0.74f, 0.26f, 1.0f};
const D2D1_COLOR_F MeterHigh = {0.96f, 0.24f, 0.28f, 1.0f};
const D2D1_COLOR_F MeterHold = {0.95f, 0.95f, 1.00f, 0.9f};
const D2D1_COLOR_F ClipOn = {0.96f, 0.16f, 0.22f, 1.0f};
const D2D1_COLOR_F ClipOff = {0.24f, 0.10f, 0.16f, 1.0f};

// 下げ幅(コンプ・ゲート等。ピンク)とレベル(緑)の塗り
const D2D1_COLOR_F Reduction = {0.95f, 0.52f, 0.72f, 1.0f};
const D2D1_COLOR_F ReductionFill = {0.95f, 0.52f, 0.72f, 0.45f};
const D2D1_COLOR_F LevelFill = {0.33f, 0.76f, 0.12f, 0.35f};

// 目標に入っている(緑)/ 注意(琥珀)/ 大きすぎる(赤)
const D2D1_COLOR_F Ok = {0.42f, 0.84f, 0.20f, 1.0f};
const D2D1_COLOR_F OkFill = {0.42f, 0.84f, 0.20f, 0.12f};
const D2D1_COLOR_F Warn = {0.98f, 0.74f, 0.26f, 1.0f};
const D2D1_COLOR_F TooLoud = {0.98f, 0.40f, 0.40f, 1.0f};

} // namespace Theme
} // namespace Madoi
