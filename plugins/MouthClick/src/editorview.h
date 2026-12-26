// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace MouthClick {

//------------------------------------------------------------------------------
// 口のクリック音の減衰の画面
//  上: 直近 8 秒の流れ(右が今)。白 = 2.5kHz 以上のレベル、黄色 = 発動のしきい値、
//      桃色の縦線 = 減衰した所、青の縦線 = 子音のアタックとみなして触らなかった所
//  上の段: プリセット、モード(Talk / Song)と遅延
//  下: ノブ 2 つ、「検出した区間だけを聞く」ボタン、減衰中ランプ、回数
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
		float highDb = -200.0f;
		float threshDb = -200.0f;
		bool repair = false;  // このフレームで減衰していた
		bool skipped = false; // このフレームで子音とみなした
	};

	Layout computeLayout () const;
	D2D1_RECT_F mapRect (const Layout& l) const { return D2D1::RectF (l.left, l.top, l.right, l.bottom); }
	D2D1_RECT_F listenButton (const Layout& l) const;
	D2D1_RECT_F presetRect () const { return D2D1::RectF (16.0f, 6.0f, 356.0f, 28.0f); }
	// モードの切り替え(0 = Talk、1 = Song)。上の段、プリセットの右
	D2D1_RECT_F modeButton (int i) const { return D2D1::RectF (372.0f + i * 92.0f, 6.0f, 460.0f + i * 92.0f, 28.0f); }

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
	float lastHigh_ = -200.0f, lastThresh_ = -200.0f;
	// 回数: 処理側の累計から、画面を開いたときの値を引いて出す
	int baseCount_ = -1, baseSkipped_ = -1;
	int lastCount_ = 0, lastSkipped_ = 0;
	double lampHold_ = 0.0; // ランプを点けておく残り時間(数 ms の減衰も見えるように)
};

} // namespace MouthClick
