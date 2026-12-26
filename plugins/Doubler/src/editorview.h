// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace Doubler {

//------------------------------------------------------------------------------
// ダブラーの画面
//  上: 声の配置図(横 = 左右の定位、縦 = 遅れ)。元の声は上の中央、重ねる声は今の遅れの位置に点で出る。
//      点の横に今の音程のずれ(セント)
//  下: 声の数(1〜4)のボタンとノブ 8 つ
//  右: 出力パネル
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 960;
	static constexpr int kDefaultHeight = 420;
	static constexpr int kMinWidth = 900;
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
		float left, top, right, bottom; // 配置図
		float panelLeft, ctrlTop;
	};
	static constexpr int kKnobs = 8;
	static constexpr int kTrail = 90; // 点の軌跡(1/30 秒ごと = 3 秒)

	Layout computeLayout () const;
	D2D1_RECT_F mapRect (const Layout& l) const { return D2D1::RectF (l.left, l.top, l.right, l.bottom); }
	D2D1_RECT_F voiceButton (const Layout& l, int i) const;
	D2D1_RECT_F presetRect () const { return D2D1::RectF (16.0f, 6.0f, 316.0f, 28.0f); }
	float panToX (const Layout& l, double pan) const;
	float msToY (const Layout& l, double ms) const;

	void drawMap (const Layout& l);
	void drawControls (const Layout& l);
	void showPresetMenu ();

	Madoi::ParamKnob* knobAt (float x, float y);
	Madoi::ParamKnob* draggingKnob ();
	void cancelDrags ();

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob knobs_[kKnobs];

	float cents_[kMaxVoices] {}, delay_[kMaxVoices] {};
	float trail_[kMaxVoices][kTrail] {};
	int trailPos_ = 0;
	double trailAcc_ = 0.0;
	bool live_ = false; // プロセッサから値が来ている
};

} // namespace Doubler
