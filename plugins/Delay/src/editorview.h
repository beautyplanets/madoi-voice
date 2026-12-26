// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace Delay {

//------------------------------------------------------------------------------
// ディレイの画面
//  上: エコーの図(横 = 時間、縦 = 大きさ)。繰り返すごとの棒。ピンポンのときは左を水色、右を桃色で出す。
//      声が出ていてダッキングで下げている間は、下げた分を薄く出す
//  下: ノブ 9 つ、音符のボタン(ms / 1/2 / 1/4. …)、ピンポンのボタン
//  右: 出力パネル
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 1120;
	static constexpr int kDefaultHeight = 516; // いちばん下にダッキングの段(96)
	static constexpr int kMinWidth = 1100;
	static constexpr int kMinHeight = 476;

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
		float left, top, right, bottom; // エコーの図
		float panelLeft, ctrlTop;
	};
	static constexpr int kKnobs = 11;     // 上の段 8 個 + ダッキングの段 3 個
	static constexpr int kMainKnobs = 8;

	Layout computeLayout () const;
	D2D1_RECT_F mapRect (const Layout& l) const { return D2D1::RectF (l.left, l.top, l.right, l.bottom); }
	D2D1_RECT_F noteButton (const Layout& l, int i) const;
	D2D1_RECT_F pingPongButton (const Layout& l) const;
	D2D1_RECT_F presetRect () const { return D2D1::RectF (16.0f, 6.0f, 316.0f, 28.0f); }
	double currentDelayMs () const;

	void drawMap (const Layout& l);
	void drawControls (const Layout& l);
	void showPresetMenu ();

	Madoi::ParamKnob* knobAt (float x, float y);
	Madoi::ParamKnob* draggingKnob ();
	void cancelDrags ();

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob knobs_[kKnobs];

	float duckDb_ = 0.0f;    // 今ダッキングで下げている量(表示用になめらかに)
	bool singing_ = false;   // 歌っていると判定している
	float wetDb_ = -200.0f;  // エコーの出力レベル
};

} // namespace Delay
