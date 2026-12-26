// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace Resonance {

//------------------------------------------------------------------------------
// 共鳴の抑制の画面
//  上: 周波数の軸(対数)に、対象帯域(網掛け)と 6 バンドのカット量(上から下へ伸びる桃色の棒、白い線は直近の最大)
//      右上に合計と最大のカット量、無声音・無音で止めているときの表示
//  下: ノブ 5 つ(量、敏感さ、先読み、帯域の下限・上限)、「抑えている成分だけを聞く」ボタン、遅延の表示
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
		float left, top, right, bottom; // 流れの図
		float panelLeft, ctrlTop;
	};
	static constexpr int kKnobs = 5;

	Layout computeLayout () const;
	D2D1_RECT_F mapRect (const Layout& l) const { return D2D1::RectF (l.left, l.top, l.right, l.bottom); }
	D2D1_RECT_F listenButton (const Layout& l) const;
	D2D1_RECT_F presetRect () const { return D2D1::RectF (16.0f, 6.0f, 356.0f, 28.0f); }

	void drawMap (const Layout& l);
	void drawControls (const Layout& l);
	void showPresetMenu ();

	Madoi::ParamKnob* knobAt (float x, float y);
	Madoi::ParamKnob* draggingKnob ();
	void cancelDrags ();

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob knobs_[kKnobs];

	float cut_[kBands] = {};  // 今のカット量(戻りはゆっくり表示)
	float peak_[kBands] = {}; // 直近の最大
	double peakHold_[kBands] = {};
	float hold_ = 0.0f; // 無声音・無音で止めている割合
	void limitRange ();  // 帯域の上限を下限の 2 倍以上に保つ
};

} // namespace Resonance
