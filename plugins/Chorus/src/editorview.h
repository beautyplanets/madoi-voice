// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace Chorus {

//------------------------------------------------------------------------------
// コーラス / フランジャーの画面
//  上: 遅れの動き(横 = 時間、右が今。縦 = 遅れ ms)。水色 = 左、桃色 = 右。声ごとに線を引く
//  下: ノブ 9 つと、モード(コーラス / フランジャー)のボタン
//  右: 出力パネル
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 1120;
	static constexpr int kDefaultHeight = 420;
	static constexpr int kMinWidth = 1100;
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
		float left, top, right, bottom; // エコーの図
		float panelLeft, ctrlTop;
	};
	static constexpr int kKnobs = 9;

	Layout computeLayout () const;
	D2D1_RECT_F mapRect (const Layout& l) const { return D2D1::RectF (l.left, l.top, l.right, l.bottom); }
	D2D1_RECT_F modeButton (const Layout& l, int i) const;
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

	double phase_ = 0.0;     // 揺れの位置(0〜1)。Processor から受け取り、来ない間は自分で進める
	float wetDb_ = -200.0f;  // 揺らした音の出力レベル
};

} // namespace Chorus
