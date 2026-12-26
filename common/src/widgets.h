// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controllerbase.h"
#include "d2dview.h"
#include "sharedstate.h"

namespace Madoi {

// ノブ(-135°〜+135°)。t: 値(0〜1)、t0: 色付きの弧の起点(例: 0dB の位置)
void drawKnob (D2DView& v, D2D1_POINT_2F center, float radius, double t, double t0, const D2D1_COLOR_F& accent);
// 押しボタン(on のときアクセント色)
void drawButton (D2DView& v, const D2D1_RECT_F& r, const wchar_t* label, bool on);
inline bool inRect (const D2D1_RECT_F& r, float x, float y)
{
	return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

//------------------------------------------------------------------------------
// 右端の出力パネル: 出力ゲインのノブ + L/R ピークメーター(-60〜+6dBFS)
//  - メーターは上昇即時、下降 24dB/秒。ピークホールド 1.5 秒
//  - 0dBFS を超えるとクリップ表示が点灯(自動で消す設定なら 5 秒後に消える。クリックでも消える)
//  - ノブ: 上下ドラッグ(Shift で細かく)、ホイール 0.5dB(Shift で 0.1dB)、ダブルクリックで 0dB
//------------------------------------------------------------------------------
class OutputPanel
{
public:
	static constexpr float kWidth = 100.0f;

	// left〜right: パネルの横範囲、top: ノブを置き始める高さ、bottom: メーターの下端、height: 画面の高さ
	void setBounds (float left, float right, float top, float bottom, float height);
	void update (double dt, SharedState* s, bool autoClear);
	void draw (D2DView& v, double gainDb);

	bool hitKnob (float x, float y) const;
	bool knobDragging () const { return dragging_; }

	// マウス操作(処理したら true)
	bool mouseDown (float x, float y, ControllerBase* c);
	bool mouseMove (float y, bool shift, ControllerBase* c);
	bool mouseUp (ControllerBase* c);
	bool doubleClick (float x, float y, ControllerBase* c);
	bool wheel (float x, float y, float notches, bool shift, ControllerBase* c);
	void cancelDrag (ControllerBase* c);

private:
	D2D1_POINT_2F knobCenter () const;
	D2D1_RECT_F meterRect (int ch) const;
	D2D1_RECT_F clipRect (int ch) const;
	float meterDbToY (const D2D1_RECT_F& r, float db) const;

	static constexpr float kMeterTopDb = 6.0f;
	static constexpr float kMeterBottomDb = -60.0f;
	static constexpr double kClipHoldSec = 5.0;

	float left_ = 0, right_ = 0, top_ = 0, bottom_ = 0, height_ = 0;
	float meterDb_[2] = {-120.0f, -120.0f};
	float holdDb_[2] = {-120.0f, -120.0f};
	double holdAge_[2] = {0.0, 0.0};
	bool clip_[2] = {false, false};
	double clipAge_[2] = {0.0, 0.0};
	bool dragging_ = false;
	float lastY_ = 0.0f;
	double dragDb_ = 0.0;
};

//------------------------------------------------------------------------------
// パラメータ 1 個につながったノブ(上にラベル、下に値)
//  - 上下ドラッグ: 200 DIP で全範囲(Shift で 1/10)
//  - ホイール: 1/100 ずつ(Shift で 1/1000)
//  - ダブルクリック: 初期値に戻す
// 変更は EditController の beginEdit / performEdit / endEdit でホストに伝える。
//------------------------------------------------------------------------------
class ParamKnob
{
public:
	static constexpr float kRadius = 19.0f;

	// arcOrigin: 色付きの弧の起点(0 = 左端、0.5 = 真上)
	void setup (Steinberg::Vst::ParamID id, const wchar_t* label, double arcOrigin = 0.0);
	void setCenter (float x, float y);
	Steinberg::Vst::ParamID id () const { return id_; }
	D2D1_POINT_2F center () const { return D2D1::Point2F (x_, y_); }

	void draw (D2DView& v, Steinberg::Vst::EditController* c, const D2D1_COLOR_F& accent) const;
	bool hit (float x, float y) const;
	bool dragging () const { return dragging_; }

	bool mouseDown (float x, float y, Steinberg::Vst::EditController* c);
	bool mouseMove (float y, bool shift, Steinberg::Vst::EditController* c);
	bool mouseUp (Steinberg::Vst::EditController* c);
	bool doubleClick (float x, float y, Steinberg::Vst::EditController* c);
	bool wheel (float x, float y, float notches, bool shift, Steinberg::Vst::EditController* c);
	void cancelDrag (Steinberg::Vst::EditController* c);

private:
	void set (Steinberg::Vst::EditController* c, double n);

	Steinberg::Vst::ParamID id_ = 0;
	const wchar_t* label_ = L"";
	double arcOrigin_ = 0.0;
	float x_ = 0, y_ = 0;
	bool dragging_ = false;
	float lastY_ = 0.0f;
	double dragValue_ = 0.0;
};

// パラメータの値を画面用の文字列にする(MappedParameter なら単位付き)
void paramText (Steinberg::Vst::EditController* c, Steinberg::Vst::ParamID id, wchar_t* buf, size_t size);
// 1 回の編集(beginEdit → 値の設定 → endEdit)
void editParam (Steinberg::Vst::EditController* c, Steinberg::Vst::ParamID id, double normalized);

} // namespace Madoi
