// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace Breath {

//------------------------------------------------------------------------------
// ブレス抑制の画面
//  上: 直近 8 秒の流れ(右が今。約 96ms 遅れた判定)。
//      白い線 = 区間のレベル、背景の色 = 判定(青 = 声、薄い桃色 = 息の候補、桃色 = 下げた)、
//      黄色の線 = 声の大きさの目安 − 声との差(これより小さいと息の候補)、灰色の線 = 下限
//  下: ノブ 4 つと「取り除いた音だけを聞く」ボタン
//  右: 出力パネル
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 900;
	static constexpr int kDefaultHeight = 420;
	static constexpr int kMinWidth = 820;
	static constexpr int kMinHeight = 380;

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
		float left, top, right, bottom; // 流れの図
		float panelLeft, ctrlTop;
	};
	static constexpr int kKnobs = 4;
	static constexpr int kHist = 1024;   // 画面のフレームごとの記録
	static constexpr double kSpanSec = 8.0;

	struct Point
	{
		float dt = 0.0f;      // 前の点からの時間
		float levelDb = -200.0f;
		float refDb = -200.0f;
		float reduceDb = 0.0f;
		int state = 0;
	};

	Layout computeLayout () const;
	D2D1_RECT_F mapRect (const Layout& l) const { return D2D1::RectF (l.left, l.top, l.right, l.bottom); }
	D2D1_RECT_F listenButton (const Layout& l) const;
	D2D1_RECT_F presetRect () const { return D2D1::RectF (16.0f, 6.0f, 316.0f, 28.0f); }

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
	float lastLevel_ = -200.0f, lastRef_ = -200.0f;
	int lastState_ = 0;
	int breaths_ = 0;      // 下げた回数(画面を開いてから)
	bool prevReduced_ = false;
};

} // namespace Breath
