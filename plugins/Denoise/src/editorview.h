// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace Denoise {

//------------------------------------------------------------------------------
// ノイズ抑制の画面
//  上: 直近 8 秒の大きさ(紫の塗り = 入力、青緑 = 出力、橙 = 取り除いた音)
//  中: 声らしさ(緑の棒)としきい値(点線)、ゲートで下げている所(赤)
//  右上: 今の値
//  下: ノブ 4 つ。右: 出力パネル
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 1000;
	static constexpr int kDefaultHeight = 470;
	static constexpr int kMinWidth = 960;
	static constexpr int kMinHeight = 430;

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
	static constexpr int kKnobs = 4;
	static constexpr int kHistory = 240; // 1/30 秒ごと = 8 秒

	Layout computeLayout () const;
	D2D1_RECT_F graphRect (const Layout& l) const { return D2D1::RectF (l.left, l.top, l.right, l.bottom); }
	D2D1_RECT_F presetRect () const { return D2D1::RectF (16.0f, 6.0f, 316.0f, 28.0f); }
	float dbToY (float top, float bottom, double db) const;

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

	float histIn_[kHistory] {}, histOut_[kHistory] {}, histRem_[kHistory] {}, histVad_[kHistory] {}, histGate_[kHistory] {};
	int histPos_ = 0;
	double histAcc_ = 0.0;
	float accIn_ = -200.0f, accOut_ = -200.0f, accRem_ = -200.0f, accVad_ = 0.0f, accGate_ = 0.0f;
	double inDb_ = -200.0, outDb_ = -200.0, remDb_ = -200.0, vad_ = 0.0, gate_ = 0.0;
	double rate_ = 0.0;
};

} // namespace Denoise
