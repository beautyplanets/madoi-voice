// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

namespace MultiComp {

//------------------------------------------------------------------------------
// マルチバンドコンプの画面
//  上: 周波数グラフ。3 つの帯域と、それぞれのゲイン(メイクアップ + マスター)を線で、
//      いまの下げ幅をそこから下向きに塗る。境目の線は横にドラッグできる
//  右上: 境目 2 つ・ニー・マスターのノブ
//  下: 帯域ごとの列(オン / ソロ、Peak / RMS、ノブ 5 つ、検出レベルと下げ幅のメーター)
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 1080;
	static constexpr int kDefaultHeight = 540;
	static constexpr int kMinWidth = 1060;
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
		float left, top, right, bottom; // 周波数グラフ
		float panelLeft;
		float bandTop, colWidth;        // 帯域の列
	};
	static constexpr int kBandKnobs = 5;
	static constexpr int kGlobalKnobs = 4;
	static constexpr int kKnobs = kBands * kBandKnobs + kGlobalKnobs;
	enum Button { kBtnActive, kBtnSolo, kBtnPeak, kBtnRms, kButtons };

	Layout computeLayout () const;
	float colLeft (const Layout& l, int band) const { return 4.0f + band * l.colWidth; }
	D2D1_RECT_F buttonRect (const Layout& l, int band, int button) const;
	D2D1_RECT_F levelMeterRect (const Layout& l, int band) const;
	D2D1_RECT_F reductionMeterRect (const Layout& l, int band) const;
	D2D1_RECT_F presetRect () const { return D2D1::RectF (16.0f, 6.0f, 316.0f, 28.0f); }

	float freqToX (const Layout& l, double hz) const;
	double xToFreq (const Layout& l, float x) const;
	float gainToY (const Layout& l, double db) const;
	float levelToY (const D2D1_RECT_F& r, double db) const;
	double yToLevel (const D2D1_RECT_F& r, float y) const;
	float grToY (const D2D1_RECT_F& r, double gr) const;
	void bandEdges (int band, double& lo, double& hi);

	void drawGraph (const Layout& l);
	void drawGlobal (const Layout& l);
	void drawBand (const Layout& l, int band);
	void showPresetMenu ();

	Madoi::ParamKnob* knobAt (float x, float y);
	Madoi::ParamKnob* draggingKnob ();
	void cancelDrags ();
	int xoverAt (const Layout& l, float x, float y); // 0 / 1、なければ -1
	int meterAt (const Layout& l, float x, float y); // 帯域、なければ -1
	void dragMove (const Layout& l);

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob knobs_[kKnobs];

	enum class Drag { None, Xover, Threshold };
	Drag drag_ = Drag::None;
	int dragIndex_ = -1; // 境目の番号 / 帯域

	// 表示用の値(帯域ごと)
	double reduction_[kBands] {}, level_[kBands] {-120.0, -120.0, -120.0};
	double holdReduction_[kBands] {}, holdAge_[kBands] {};
};

} // namespace MultiComp
