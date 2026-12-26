// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace DeRev {

//------------------------------------------------------------------------------
// 部屋の響きを引く画面
//  上: 直近 8 秒の流れ(右が今)。桃色 = Tail が引いている量、橙 = Box が引いている量(上から下へ)
//  下: 左から Tail(量・残響時間)、Box(量・中心)、共通(分析窓・敏感さ)、「引いている成分だけを聞く」と遅延
//      セクションごとに見出しと、今引いている量の棒を出す
//  右: 出力パネル
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 984;
	static constexpr int kDefaultHeight = 420;
	static constexpr int kMinWidth = 904;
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
	static constexpr int kKnobs = 6;
	static constexpr int kHist = 1024; // 画面のフレームごとの記録
	static constexpr double kSpanSec = 8.0;

	struct Point
	{
		float dt = 0.0f; // 前の点からの時間
		float tailDb = 0.0f;
		float boxDb = 0.0f;
	};

	Layout computeLayout () const;
	D2D1_RECT_F mapRect (const Layout& l) const { return D2D1::RectF (l.left, l.top, l.right, l.bottom); }
	D2D1_RECT_F listenButton (const Layout& l) const;
	D2D1_RECT_F presetRect () const { return D2D1::RectF (16.0f, 6.0f, 356.0f, 28.0f); }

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
	float tailNow_ = 0.0f, boxNow_ = 0.0f; // 今の量(戻りはゆっくり表示)
	float latencyMs_ = -1.0f;              // 処理側から来た遅延(まだ来ていなければ負)
	float knobX (int i) const;             // ノブの位置(セクションごとにまとめる)
};

} // namespace DeRev
