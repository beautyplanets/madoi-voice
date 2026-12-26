// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace Comp {

//------------------------------------------------------------------------------
// コンプの画面
//  左上: 入出力の特性(横 = 入力、縦 = 出力)。いまの検出レベルを点で示す。横ドラッグでしきい値
//  中央: 直近 6 秒の履歴(入力レベル = 下から、下げ幅 = 上から赤)。しきい値の線を上下にドラッグ
//  右: 検出レベル(しきい値つき)と下げ幅のメーター、出力パネル
//  下: ノブと Peak / RMS
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 980;
	static constexpr int kDefaultHeight = 440;
	static constexpr int kMinWidth = 960;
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
		float top, bottom;              // グラフの上下
		float curveLeft, curveRight;    // 入出力の特性
		float histLeft, histRight;      // 履歴
		float meterLeft;                // メーター
		float panelLeft;                // 出力パネル
		float ctrlTop;                  // ノブの段
	};
	static constexpr int kKnobs = 8;
	static constexpr int kHistory = 360; // 60 回 / 秒 × 6 秒

	Layout computeLayout () const;
	D2D1_RECT_F curveRect (const Layout& l) const { return D2D1::RectF (l.curveLeft, l.top, l.curveRight, l.bottom); }
	D2D1_RECT_F histRect (const Layout& l) const { return D2D1::RectF (l.histLeft, l.top, l.histRight, l.bottom); }
	D2D1_RECT_F levelMeterRect (const Layout& l) const;
	D2D1_RECT_F reductionMeterRect (const Layout& l) const;
	D2D1_RECT_F presetRect () const { return D2D1::RectF (16.0f, 6.0f, 316.0f, 28.0f); }
	D2D1_RECT_F detectRect (const Layout& l, int k) const;

	float dbToX (const Layout& l, double db) const;
	double xToDb (const Layout& l, float x) const;
	float dbToY (float top, float bottom, double db) const;     // レベル(0〜kBottomDb)
	double yToDb (float top, float bottom, float y) const;
	float grToY (float top, float bottom, double gr) const;     // 下げ幅(0〜kGrRange、上から)

	void drawCurve (const Layout& l);
	void drawHistory (const Layout& l);
	void drawMeters (const Layout& l);
	void drawControls (const Layout& l);
	void showPresetMenu ();

	Madoi::ParamKnob* knobAt (float x, float y);
	Madoi::ParamKnob* draggingKnob ();
	void cancelDrags ();

	enum class Drag { None, CurveThreshold, HistThreshold, MeterThreshold };
	Drag thresholdHit (const Layout& l, float x, float y) const;
	void dragThreshold (const Layout& l);

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob knobs_[kKnobs];
	Drag drag_ = Drag::None;

	// 表示用の値
	double reduction_ = 0.0, level_ = -120.0;
	double holdReduction_ = 0.0, holdAge_ = 0.0;
	float histLevel_[kHistory] {}, histGr_[kHistory] {};
	int histPos_ = 0;
	double histAcc_ = 0.0;
};

} // namespace Comp
