// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controller.h"
#include "d2dview.h"
#include "widgets.h"

#include <vector>

namespace DeEsser {

//------------------------------------------------------------------------------
// ディエッサーの画面(簡素版)
//  上: 1k〜20kHz の帯域グラフ。検出・抑制する帯域を色付きで示し、いまの下げ幅を
//      0dB から下向きに塗る(どの帯域がどれだけ下がったかが一目で分かる)。横ドラッグで周波数
//  右: 検出レベル(しきい値の線をドラッグ)と下げ幅のメーター、出力パネル
//  下: ノブ(周波数・幅・しきい値・最大量・戻り)と切り替えボタン
//------------------------------------------------------------------------------
class EditorView : public Madoi::D2DView
{
public:
	static constexpr int kDefaultWidth = 900;
	static constexpr int kDefaultHeight = 400;
	static constexpr int kMinWidth = 880;
	static constexpr int kMinHeight = 340;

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
		float left, top, right, bottom;   // 帯域グラフ
		float meterLeft, meterRight;      // 検出・下げ幅のメーター
		float panelLeft;                  // 出力パネル
		float ctrlTop;                    // ノブ・ボタンの段
	};
	struct Choice
	{
		Steinberg::Vst::ParamID id;
		const wchar_t* label;
		std::vector<const wchar_t*> options;
	};

	Layout computeLayout () const;
	D2D1_RECT_F levelMeterRect (const Layout& l) const;
	D2D1_RECT_F reductionMeterRect (const Layout& l) const;
	D2D1_RECT_F choiceRect (const Layout& l, int group, int option) const;
	float levelToY (const D2D1_RECT_F& r, double db) const;
	double yToLevel (const D2D1_RECT_F& r, float y) const;
	float reductionToY (float top, float bottom, double db) const;
	void bandEdges (double& lo, double& hi);
	bool inGraph (const Layout& l, float x, float y) const;
	float freqToX (const Layout& l, double hz) const;
	double xToFreq (const Layout& l, float x) const;

	void drawGraph (const Layout& l);
	void drawMeters (const Layout& l);
	void drawControls (const Layout& l);
	void drawReadout (const Layout& l);

	Madoi::ParamKnob* knobAt (float x, float y);
	Madoi::ParamKnob* draggingKnob ();
	void cancelDrags ();

	Controller* controller_ = nullptr;
	mutable Madoi::OutputPanel panel_;
	Madoi::ParamKnob knobs_[5];
	std::vector<Choice> choices_;

	// 表示用の値
	double reduction_ = 0.0;  // 下げ幅(dB、表示用に下降をゆっくり)
	double level_ = -120.0;   // 検出レベル(dB)
	double holdReduction_ = 0.0; // 下げ幅のピークホールド(1.5 秒)
	double holdAge_ = 0.0;

	// ドラッグ中のもの
	enum class Drag { None, Freq, Threshold };
	Drag drag_ = Drag::None;
};

} // namespace DeEsser
