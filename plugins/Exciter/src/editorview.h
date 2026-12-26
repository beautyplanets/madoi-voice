// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace Exciter {

//------------------------------------------------------------------------------
// エキサイターの画面
//  上: 周波数の図。元にする帯域(水色)、倍音が出る所(桃色、高さ = 量)、空気感のシェルフの線。
//      右に、足している倍音の大きさ(元の声との差)と、歯擦音で下げている量のメーター
//  下: ノブ 6 つ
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
		float left, top, right, bottom; // 周波数の図
		float meterLeft;                // メーター
		float panelLeft, ctrlTop;
	};
	static constexpr int kKnobs = 6;

	Layout computeLayout () const;
	D2D1_RECT_F mapRect (const Layout& l) const { return D2D1::RectF (l.left, l.top, l.right, l.bottom); }
	D2D1_RECT_F presetRect () const { return D2D1::RectF (16.0f, 6.0f, 316.0f, 28.0f); }

	void drawMap (const Layout& l);
	void drawMeters (const Layout& l);
	void drawControls (const Layout& l);
	void showPresetMenu ();

	Madoi::ParamKnob* knobAt (float x, float y);
	Madoi::ParamKnob* draggingKnob ();
	void cancelDrags ();

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob knobs_[kKnobs];

	float harmRel_ = -60.0f; // 倍音 − 元の声(dB、表示用になめらかに)
	float guard_ = 0.0f;     // 歯擦音で下げている量
	bool live_ = false;
};

} // namespace Exciter
