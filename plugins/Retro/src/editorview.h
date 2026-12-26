// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace Retro {

//------------------------------------------------------------------------------
// レトロ音源エンハンサーの画面
//  上: 音色(低音・耳あたり・やわらかさ)の周波数特性。点をドラッグで調整
//      低音と耳あたりの点は縦横(ゲインと周波数)、やわらかさの点は横(周波数)
//  下: ノブ 8 つ
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 900;
	static constexpr int kDefaultHeight = 400;
	static constexpr int kMinWidth = 860;
	static constexpr int kMinHeight = 360;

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
	static constexpr int kKnobs = 8;
	enum Handle { kNone = -1, kHandleBass, kHandleHarsh, kHandleSoft, kHandles };

	Layout computeLayout () const;
	D2D1_RECT_F presetRect () const { return D2D1::RectF (16.0f, 6.0f, 316.0f, 28.0f); }
	float freqToX (const Layout& l, double hz) const;
	double xToFreq (const Layout& l, float x) const;
	float dbToY (const Layout& l, double db) const;
	double yToDb (const Layout& l, float y) const;
	D2D1_POINT_2F handlePos (const Layout& l, int h);
	int handleAt (const Layout& l, float x, float y);
	void dragHandle (const Layout& l);
	void beginHandle (int h);
	void endHandle ();

	void drawGraph (const Layout& l);
	void drawControls (const Layout& l);
	void showPresetMenu ();

	Madoi::ParamKnob* knobAt (float x, float y);
	Madoi::ParamKnob* draggingKnob ();
	void cancelDrags ();

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob knobs_[kKnobs];
	int drag_ = kNone;
};

} // namespace Retro
