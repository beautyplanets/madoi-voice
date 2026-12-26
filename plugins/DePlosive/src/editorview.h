// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace DePlosive {

//------------------------------------------------------------------------------
// 破裂音の抑制の画面
//  上: 直近 8 秒の流れ(右が今)。橙 = 低域(20〜120Hz)、白 = 声の帯域(300Hz〜3kHz)、
//      黄色 = 発動のしきい値(橙がこれを超え、かつ急に上がったら発動)、桃色の背景 = 検出中、
//      上からの桃色の帯 = 下げた量
//  下: ノブ 2 つ、「検出する低域だけを聞く」ボタン、検出中ランプ、減衰量メーター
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
	static constexpr int kKnobs = 2;
	static constexpr int kHist = 1024; // 画面のフレームごとの記録
	static constexpr double kSpanSec = 8.0;

	struct Point
	{
		float dt = 0.0f; // 前の点からの時間
		float lowDb = -200.0f;
		float midDb = -200.0f;
		float threshDb = -200.0f;
		float reduceDb = 0.0f;
		bool detect = false;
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
	float lastLow_ = -200.0f, lastMid_ = -200.0f, lastThresh_ = -200.0f;
	int count_ = 0;          // 検出した回数(画面を開いてから)
	bool prevDetect_ = false;
	double lampHold_ = 0.0;  // ランプを点けておく残り時間(短い検出も見えるように)
	float meterDb_ = 0.0f;   // メーターの表示(戻りはゆっくり)
	float peakDb_ = 0.0f;    // 直近の最大
	double peakHold_ = 0.0;
};

} // namespace DePlosive
