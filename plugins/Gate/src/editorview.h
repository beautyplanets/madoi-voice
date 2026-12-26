// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace Gate {

//------------------------------------------------------------------------------
// ゲートの画面
//  左: 直近 6 秒の履歴(キーのレベル = 下から緑、下げ幅 = 上から橙)。しきい値の線を上下にドラッグ
//      点線 = 閉じるレベル(しきい値 − ヒステリシス)
//  右: キーのレベル(しきい値つき)と下げ幅のメーター、出力パネル
//  下: ノブ 8 つと、動作(ゲート / ダッキング)・キー(内部 / 外部)・キー試聴のボタン
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 1040;
	static constexpr int kDefaultHeight = 400;
	static constexpr int kMinWidth = 1020;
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
		float left, top, right, bottom; // 履歴
		float meterLeft, panelLeft, ctrlTop;
	};
	static constexpr int kKnobs = 8;
	enum Button { kBtnGate, kBtnDuck, kBtnInternal, kBtnExternal, kBtnListen, kButtons };
	static constexpr int kHistory = 360;

	Layout computeLayout () const;
	D2D1_RECT_F histRect (const Layout& l) const { return D2D1::RectF (l.left, l.top, l.right, l.bottom); }
	D2D1_RECT_F levelMeterRect (const Layout& l) const;
	D2D1_RECT_F reductionMeterRect (const Layout& l) const;
	D2D1_RECT_F buttonRect (const Layout& l, int b) const;
	D2D1_RECT_F presetRect () const { return D2D1::RectF (16.0f, 6.0f, 316.0f, 28.0f); }

	float dbToY (float top, float bottom, double db) const;
	double yToDb (float top, float bottom, float y) const;
	float grToY (float top, float bottom, double gr) const;

	void drawHistory (const Layout& l);
	void drawMeters (const Layout& l);
	void drawControls (const Layout& l);
	void showPresetMenu ();

	Madoi::ParamKnob* knobAt (float x, float y);
	Madoi::ParamKnob* draggingKnob ();
	void cancelDrags ();

	enum class Drag { None, HistThreshold, MeterThreshold };
	Drag thresholdHit (const Layout& l, float x, float y) const;
	void dragThreshold (const Layout& l);

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob knobs_[kKnobs];
	Drag drag_ = Drag::None;

	double reduction_ = 0.0, level_ = -120.0;
	double holdReduction_ = 0.0, holdAge_ = 0.0;
	float histLevel_[kHistory] {}, histGr_[kHistory] {};
	int histPos_ = 0;
	double histAcc_ = 0.0;
	double noExternalFor_ = 0.0; // 外部キーが来ていない時間(秒)
};

} // namespace Gate
