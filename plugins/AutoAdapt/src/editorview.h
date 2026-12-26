// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace AutoAdapt {

//------------------------------------------------------------------------------
// AutoAdapt の画面
//  上: 判定したキー(大きく)、確信度のメーター(しきい値の印つき)、状態、今渡しているキー
//  中: ボタン(再判定 / このキーで確定 / 手動確定を外す)、手動で選ぶ 12 音 + メジャー / マイナー
//  下: Mode(Auto / Manual)、Analysis Time、Confidence Threshold。右: 出力パネル
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 920;
	static constexpr int kDefaultHeight = 460;
	static constexpr int kMinWidth = 880;
	static constexpr int kMinHeight = 440;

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
		float width, height, panelLeft, ctrlTop;
	};
	static constexpr int kKnobs = 2;

	Layout computeLayout () const;
	D2D1_RECT_F reanalyzeButton () const { return D2D1::RectF (24.0f, 222.0f, 164.0f, 250.0f); }
	D2D1_RECT_F confirmButton () const { return D2D1::RectF (176.0f, 222.0f, 356.0f, 250.0f); }
	D2D1_RECT_F clearButton () const { return D2D1::RectF (368.0f, 222.0f, 528.0f, 250.0f); }
	D2D1_RECT_F keyButton (int k) const;
	D2D1_RECT_F modeButton (int m) const; // メジャー / マイナー(手動で選ぶ用)
	D2D1_RECT_F autoManualButton (const Layout& l, int m) const;

	void drawTop (const Layout& l);
	void drawManual (const Layout& l);
	void drawControls (const Layout& l);

	Madoi::ParamKnob* knobAt (float x, float y);
	Madoi::ParamKnob* draggingKnob ();
	void cancelDrags ();

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob knobs_[kKnobs];
	Microsoft::WRL::ComPtr<IDWriteTextFormat> bigFormat_;

	// Processor から
	bool known_ = false;
	int status_ = kStatusWaiting;
	bool hasResult_ = false;
	int tonic_ = 0, mode_ = 0;
	double conf_ = 0.0, progress_ = 0.0;
	int appliedState_ = 0, appliedTonic_ = 0, appliedMode_ = 0;
	float levelDb_ = -200.0f;
	int pickMode_ = -1; // 手動で選ぶときのメジャー / マイナー(-1 = 判定に合わせる)
};

} // namespace AutoAdapt
