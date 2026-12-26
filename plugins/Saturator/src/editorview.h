// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace Saturator {

//------------------------------------------------------------------------------
// サチュレーターの画面
//  左上: 飽和の曲線(横 = 入力、縦 = 出力。補償の前)。点線 = そのまま(飽和なし)
//        今の入力のピークの所に印
//  右上: 直近 8 秒の流れ(右が今)。白 = 入力のレベル、桃色 = 出力のレベル(補償の後、出力ゲインの前)
//        2 本が重なっていれば、音量が変わらず音色だけ変わっている
//  下: ノブ 2 つ(量 / Mix)、補償の量、削れた量、遅延の表示
//  右: 出力パネル
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 960;
	static constexpr int kDefaultHeight = 440;
	static constexpr int kMinWidth = 860;
	static constexpr int kMinHeight = 400;

	explicit EditorView (Controller* controller);
	~EditorView () override;

protected:
	void draw () override;
	void onFrame (double dt) override;
	bool onWheelNotches (float notches, bool ctrl, bool shift) override;
	LRESULT handleMessage (UINT msg, WPARAM wp, LPARAM lp) override;

private:
	struct Layout
	{
		float width, height;
		float curveLeft, curveRight;    // 曲線の図(正方形)
		float left, top, right, bottom; // 流れの図
		float panelLeft, ctrlTop;
	};
	static constexpr int kKnobs = 2;
	static constexpr int kHist = 1024; // 画面のフレームごとの記録
	static constexpr double kSpanSec = 8.0;

	struct Point
	{
		float dt = 0.0f; // 前の点からの時間
		float inDb = -200.0f;
		float outDb = -200.0f;
	};

	Layout computeLayout () const;
	D2D1_RECT_F presetRect () const { return D2D1::RectF (16.0f, 6.0f, 356.0f, 28.0f); }

	void drawCurve (const Layout& l);
	void drawMap (const Layout& l);
	void drawControls (const Layout& l);
	void showPresetMenu ();

	Madoi::ParamKnob* knobAt (float x, float y);
	Madoi::ParamKnob* draggingKnob ();
	void cancelDrags ();

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob knobs_[kKnobs];

	Point hist_[kHist];
	int histPos_ = 0;
	float lastIn_ = -200.0f, lastOut_ = -200.0f;
	float compDb_ = 0.0f;   // 補償の量
	float squashDb_ = 0.0f; // 削れた量(表示用、戻りはゆっくり)
	float peakIn_ = 0.0f;   // 曲線の図の印(入力のピーク、振幅)
};

} // namespace Saturator
