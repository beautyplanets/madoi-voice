// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace VoiceChanger {

//------------------------------------------------------------------------------
// ボイスチェンジャーの画面
//  上: 入力の F0(薄い紫)と変換後の F0(青緑)の軌跡(直近 7 秒、対数軸)
//  下: ノブ 10 個
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 1000;
	static constexpr int kDefaultHeight = 420;
	static constexpr int kMinWidth = 960;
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
		float left, top, right, bottom;
		float panelLeft, ctrlTop;
	};
	static constexpr int kKnobs = 10;
	static constexpr int kHistory = 420; // 約 7 秒(60fps)

	Layout computeLayout () const;
	D2D1_RECT_F presetRect () const { return D2D1::RectF (16.0f, 6.0f, 336.0f, 28.0f); }
	float hzToY (const Layout& l, double hz) const;

	void drawGraph (const Layout& l);
	void drawControls (const Layout& l);
	void showPresetMenu ();

	Madoi::ParamKnob* knobAt (float x, float y);
	Madoi::ParamKnob* draggingKnob ();
	void cancelDrags ();

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob knobs_[kKnobs];
	float inHist_[kHistory] {};
	float outHist_[kHistory] {};
	int histPos_ = 0;
};

} // namespace VoiceChanger
