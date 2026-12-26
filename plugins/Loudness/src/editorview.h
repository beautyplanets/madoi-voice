// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace Loudness {

//------------------------------------------------------------------------------
// ラウドネスメーターの画面
//  左: 数値(短期・瞬時・統合・LRA・トゥルーピークの最大・計測時間・目標との差)
//  右: 直近 3 分の短期(線)と瞬時(薄い線)。目標の線と ±1LU の帯
//  下: 目標のノブと、よく使う目標のボタン、リセット
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 920;
	static constexpr int kDefaultHeight = 440;
	static constexpr int kMinWidth = 880;
	static constexpr int kMinHeight = 400;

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
		float numLeft, numRight;      // 数値
		float left, top, right, bottom; // 履歴
		float panelLeft, ctrlTop;
	};
	static constexpr int kHistory = 1800; // 10 回 / 秒 × 3 分
	static constexpr int kTargets = 3;

	Layout computeLayout () const;
	D2D1_RECT_F targetRect (const Layout& l, int k) const;
	D2D1_RECT_F resetRect (const Layout& l) const;
	float lufsToY (const Layout& l, double v) const;

	void drawNumbers (const Layout& l);
	void drawHistory (const Layout& l);
	void drawControls (const Layout& l);

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob targetKnob_;

	double momentary_ = -70.0, shortTerm_ = -70.0, integrated_ = -70.0, lra_ = 0.0;
	double tpMax_ = -200.0, seconds_ = 0.0;
	float histS_[kHistory], histM_[kHistory];
	int histPos_ = 0;
	double histAcc_ = 0.0;
};

} // namespace Loudness
