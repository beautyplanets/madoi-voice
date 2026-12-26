// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace Harmony {

//------------------------------------------------------------------------------
// ハーモナイザーの画面
//  上: 直近 8 秒の音程(紫 = 歌った声、青緑 = ハモり 1、黄 = ハモり 2。横線 = スケールの音、ピンク = 主音)
//  右上: 今の音とハモりの音
//  下: キー(12 個)とスケールのボタン、全体のノブ 4 つ、ハモりごとのノブ 3 つ × 2
//  右: 出力パネル
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 1100;
	static constexpr int kDefaultHeight = 560;
	static constexpr int kMinWidth = 1060;
	static constexpr int kMinHeight = 520;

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
		float left, top, right, bottom; // グラフ
		float infoLeft, panelLeft, ctrlTop;
	};
	static constexpr int kKnobs = 11; // 全体 4 + ハモり 3 × 2 + Window
	static constexpr int kHistory = 240; // 1/30 秒ごと = 8 秒

	Layout computeLayout () const;
	D2D1_RECT_F graphRect (const Layout& l) const { return D2D1::RectF (l.left, l.top, l.right, l.bottom); }
	D2D1_RECT_F keyButton (const Layout& l, int k) const;
	D2D1_RECT_F scaleButton (const Layout& l, int s) const;
	D2D1_RECT_F sourceButton (const Layout& l, int s) const; // 0 = 手動、1 = AutoAdapt
	D2D1_RECT_F presetRect () const { return D2D1::RectF (16.0f, 6.0f, 316.0f, 28.0f); }
	float noteToY (const Layout& l, double note) const;

	void drawGraph (const Layout& l);
	void drawInfo (const Layout& l);
	void drawControls (const Layout& l);
	void showPresetMenu ();

	Madoi::ParamKnob* knobAt (float x, float y);
	Madoi::ParamKnob* draggingKnob ();
	void cancelDrags ();

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob knobs_[kKnobs];

	float histIn_[kHistory] {}, histV_[kVoices][kHistory] {};
	int histPos_ = 0;
	double histAcc_ = 0.0;
	float accIn_ = 0.0f, accV_[kVoices] {};
	double inNote_ = 0.0, voiceNote_[kVoices] {};
	double quietFor_ = 9.0;     // 無声が続いている時間
	double center_ = 55.0;      // グラフの縦の中心(MIDI ノート番号)
	// 今使っているキー(Processor から)
	bool keyKnown_ = false;     // Processor から届いた
	bool keyValid_ = false;
	bool keyUnable_ = false; // AutoAdapt が判定不可(判定したが確信度不足)
	bool keyFromAuto_ = false;
	int keyTonic_ = 0, keyScale_ = kScaleMajor;
	void effectiveKey (int& key, int& scale, bool& valid) const;
};

} // namespace Harmony
