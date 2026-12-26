// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace Tune {

//------------------------------------------------------------------------------
// ピッチコレクターの画面
//  上: 直近 8 秒の音程(縦 = 半音の目盛り。スケール内の音は明るく、音名つき)
//      紫 = 入力の音程、青緑 = 直した後の音程。縦の範囲は歌っている高さに自動で合わせる
//  右上: 今の音(音名とずれのセント)、補正量
//  下: キー(12 個)とスケール(5 個)のボタン、ノブ 4 つ
//  右: 出力パネル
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
	D2D1_RECT_F keyButton (const Layout& l, int k) const;
	D2D1_RECT_F scaleButton (const Layout& l, int s) const;
	D2D1_RECT_F sourceButton (const Layout& l, int s) const; // 0 = 手動、1 = AutoAdapt
	void effectiveKey (int& key, int& scale, bool& valid) const;
	// 今使っているキー(Processor から)
	bool keyKnown_ = false, keyValid_ = false, keyFromAuto_ = false;
	bool keyUnable_ = false; // AutoAdapt が判定不可(判定したが確信度不足)
	int keyTonic_ = 0, keyScale_ = 0;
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

	float histIn_[kHistory] {}, histOut_[kHistory] {};
	int histPos_ = 0;
	double histAcc_ = 0.0;
	float accIn_ = 0.0f, accOut_ = 0.0f;
	double inNote_ = 0.0, outNote_ = 0.0, target_ = 0.0, cents_ = 0.0;
	double quietFor_ = 9.0;     // 無声が続いている時間
	double center_ = 55.0;      // グラフの縦の中心(MIDI ノート番号)
};

} // namespace Tune
