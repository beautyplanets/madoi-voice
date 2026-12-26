// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "monitor.h"
#include "widgets.h"

#include <vector>

namespace PitchMonitor {

//------------------------------------------------------------------------------
// 音高モニターの画面
//  左: 今の音(音名を大きく)、周波数、セントのずれのメーター。その下に、スペクトルの強い山の一覧
//  右上: 音高の流れ(横 = 時間、縦 = 音名。右端が今)
//  右下: スペクトル(40Hz〜8kHz)。強い山に音名、声の倍音の位置に線、下に鍵盤
//  下: ノブ 4 つ。上の端: 表記(C D E / ドレミ)と一時停止のボタン
//  右: 出力パネル
//  解析は画面の側で行う(Processor が流している入力の波形を読む)
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 1180;
	static constexpr int kDefaultHeight = 620;
	static constexpr int kMinWidth = 1000;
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
		float panelLeft, ctrlTop;
		D2D1_RECT_F readout;  // 今の音
		D2D1_RECT_F peakList; // 山の一覧
		D2D1_RECT_F hist;     // 音高の流れ
		D2D1_RECT_F spec;     // スペクトル
		D2D1_RECT_F keys;     // 鍵盤
	};
	static constexpr int kKnobs = 4;

	Layout computeLayout () const;
	D2D1_RECT_F namesButton () const { return D2D1::RectF (16.0f, 6.0f, 176.0f, 28.0f); }
	D2D1_RECT_F freezeButton () const { return D2D1::RectF (184.0f, 6.0f, 284.0f, 28.0f); }
	bool doremi () const;
	double refA4 () const;

	void readInput (double dt);
	void drawReadout (const Layout& l);
	void drawPeakList (const Layout& l);
	void drawHistory (const Layout& l);
	void drawSpectrum (const Layout& l);
	void drawControls (const Layout& l);

	Madoi::ParamKnob* knobAt (float x, float y);
	Madoi::ParamKnob* draggingKnob ();
	void cancelDrags ();

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob knobs_[kKnobs];
	ComPtr<IDWriteTextFormat> bigFormat_, midFormat_;

	Analyzer analyzer_;
	std::vector<float> buf_;
	uint64_t readPos_ = 0;
	bool started_ = false;
	double now_ = 0.0;          // 画面の時計(秒)。止めている間は進めない
	double shownCents_ = 0.0;   // 表示用(なめらかに)
	double rangeLo_ = 48.0, rangeHi_ = 72.0; // 音高の流れの縦の範囲(MIDI の番号、なめらかに)
	bool frozen_ = false;
};

} // namespace PitchMonitor
