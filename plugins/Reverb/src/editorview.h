// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace Reverb {

//------------------------------------------------------------------------------
// リバーブの画面
//  上: 波紋の図(左の顔から反射の粒と残響の波が広がる)。部屋の壁と聴く人をドラッグできる
//  右上: 原音・初期反射・残響の オン/オフ とゲイン
//  下 2 段: ノブ(部屋 / 音色)
//  いちばん下: ダッキング(歌っている間だけ響きを下げる。Delay と同じ配置)
//  右: 出力パネル(共通)
//  左上: プリセット
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 1060;
	static constexpr int kDefaultHeight = 596;
	static constexpr int kMinWidth = 1040;
	static constexpr int kMinHeight = 566;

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
		float left, top;                // ノブとボタンの基準
		D2D1_RECT_F map;                // 波紋の図
		float cx, cy, radius;           // その中心と、外周の半径
		float mixLeft, panelLeft, ctrlTop;
	};
	static constexpr int kKnobs = 21; // 部屋 7 + 音色 8 + 原音・反射・残響のゲイン 3 + ダッキング 3

	Layout computeLayout () const;
	float timeToRadius (const Layout& l, double ms) const;
	double radiusToTime (const Layout& l, float radius) const;
	double visibleAngle (const Layout& l, float radius, float margin) const;
	D2D1_RECT_F presetRect () const;
	D2D1_RECT_F linkRect () const;
	D2D1_RECT_F partRect (const Layout& l, int part) const;

	void drawMap (const Layout& l);
	void drawFace (float x, float y, float size, const D2D1_COLOR_F& color);
	void drawArc (const Layout& l, float radius, double angle, const D2D1_COLOR_F& color, float width, bool dashed);
	void fillPolygon (const std::vector<D2D1_POINT_2F>& pts, const D2D1_COLOR_F& color);
	void drawMixer (const Layout& l);
	void showPresetMenu ();

	Madoi::ParamKnob* knobAt (float x, float y);
	Madoi::ParamKnob* draggingKnob ();
	bool knobEnabled (const Madoi::ParamKnob& k);

	enum class Drag { None, Room, Distance };
	Drag markerAt (const Layout& l, float x, float y);

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob knobs_[kKnobs];
	Drag drag_ = Drag::None;
	float duckDb_ = 0.0f;   // ダッキングで下げている量(表示用)
	bool singing_ = false;  // 歌っていると判定しているか
	double ripple_ = 0.0;   // 波紋の動き(0〜1)
};

} // namespace Reverb
