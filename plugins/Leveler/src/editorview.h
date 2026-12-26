// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace Leveler {

//------------------------------------------------------------------------------
// オートレベラーの画面
//  左上: 直近 12 秒の大きさ(入力 = 薄い紫の塗り、出力 = 青緑の線)。目標の線と感度の点線は上下にドラッグ
//  左下: 補正量の履歴(0dB を中心に上げる = 青緑、下げる = 橙)。範囲の上限・下限を点線で
//  右: 入力・補正量・出力のメーター、出力パネル
//  下: ノブ 8 つと、声の検出ランプ・サイドチェーンの状態
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 1040;
	static constexpr int kDefaultHeight = 460;
	static constexpr int kMinWidth = 1000;
	static constexpr int kMinHeight = 420;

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
		float left, right;
		float levelTop, levelBottom; // 大きさの履歴
		float rideTop, rideBottom;   // 補正量の履歴
		float meterLeft, panelLeft, ctrlTop;
	};
	static constexpr int kKnobs = 8;
	static constexpr int kHistory = 360; // 1/30 秒ごと = 12 秒

	Layout computeLayout () const;
	D2D1_RECT_F levelRect (const Layout& l) const { return D2D1::RectF (l.left, l.levelTop, l.right, l.levelBottom); }
	D2D1_RECT_F rideRect (const Layout& l) const { return D2D1::RectF (l.left, l.rideTop, l.right, l.rideBottom); }
	D2D1_RECT_F meterRect (const Layout& l, int i) const; // 0 = 入力、1 = 補正量、2 = 出力
	D2D1_RECT_F presetRect () const { return D2D1::RectF (16.0f, 6.0f, 316.0f, 28.0f); }

	float dbToY (float top, float bottom, double db) const;
	double yToDb (float top, float bottom, float y) const;
	float rideToY (float top, float bottom, double db) const;

	void drawLevelHistory (const Layout& l);
	void drawRideHistory (const Layout& l);
	void drawMeters (const Layout& l);
	void drawControls (const Layout& l);
	void showPresetMenu ();

	Madoi::ParamKnob* knobAt (float x, float y);
	Madoi::ParamKnob* draggingKnob ();
	void cancelDrags ();

	enum class Drag { None, Target, Sensitivity };
	Drag lineHit (const Layout& l, float x, float y) const;
	void dragLine (const Layout& l);
	Steinberg::Vst::ParamID dragParam () const { return drag_ == Drag::Target ? kParamTarget : kParamSensitivity; }

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob knobs_[kKnobs];
	Drag drag_ = Drag::None;

	double inLevel_ = -120.0, outLevel_ = -120.0, ride_ = 0.0, music_ = -120.0, target_ = kSpecTarget.def;
	double activeFor_ = 0.0;     // 声を検出してからの時間(ランプ用)
	double noExternalFor_ = 9.0; // サイドチェーンが来ていない時間
	float histIn_[kHistory] {}, histOut_[kHistory] {}, histRide_[kHistory] {}, histTarget_[kHistory] {};
	bool histActive_[kHistory] {};
	int histPos_ = 0;
	double histAcc_ = 0.0;
	// 1 フレームの間に来た値(履歴の 1 点にまとめる)
	float accIn_ = -200.0f, accOut_ = -200.0f, accRide_ = 0.0f;
	bool accActive_ = false;
};

} // namespace Leveler
