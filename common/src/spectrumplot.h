// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "analyzer.h"
#include "d2dview.h"
#include "sharedstate.h"

namespace Madoi {

//------------------------------------------------------------------------------
// スペクトル表示のグラフ(20Hz〜20kHz の対数軸)
//  - 処理後(主役)と処理前(参考、半透明)のスペクトルを重ねて描く
//  - 周波数の目盛り、右側のスペクトル dB の目盛り、左上の凡例
//  - ホイール: dB 範囲を 3dB ずつ上下 / Ctrl+ホイール: 幅を 6dB ずつ拡大縮小
// 左側の目盛り(EQ ゲインなど)は使う側で描く。
//------------------------------------------------------------------------------
class SpectrumPlot
{
public:
	void setRect (float left, float top, float right, float bottom);
	float left () const { return left_; }
	float top () const { return top_; }
	float right () const { return right_; }
	float bottom () const { return bottom_; }
	float width () const { return right_ - left_; }
	float height () const { return bottom_ - top_; }
	bool contains (float x, float y) const { return x >= left_ && x <= right_ && y >= top_ && y <= bottom_; }

	float freqToX (double hz) const;
	double xToFreq (float x) const;
	float specDbToY (float db) const;
	float yToSpecDb (float y) const;

	void update (double dt, SharedState* s);

	void createResources (D2DView& v);
	void discardResources ();

	void drawBackground (D2DView& v);
	void drawFreqGrid (D2DView& v);
	void drawSpecAxis (D2DView& v, float rightLimit); // 右の目盛り(right()〜rightLimit に文字)
	void drawSpectra (D2DView& v);                    // クリップは使う側で
	void drawFrame (D2DView& v);
	// 凡例(左上)。outName: 処理後、inName: 処理前(クリックで表示切り替え)
	void drawLegend (D2DView& v, const wchar_t* outName, const wchar_t* inName);
	bool legendClick (float x, float y);

	bool showInput = true;

	void shiftRange (float notches, bool zoom);
	void resetRange ();

	const SpectrumAnalyzer& input () const { return in_; }
	const SpectrumAnalyzer& output () const { return out_; }

private:
	void buildPoints (const SpectrumAnalyzer& a, std::vector<D2D1_POINT_2F>& pts) const;
	D2D1_RECT_F legendInputRect () const;

	float left_ = 0, top_ = 0, right_ = 1, bottom_ = 1;
	float specTop_ = -18.0f;
	float specBottom_ = -72.0f;
	SpectrumAnalyzer in_, out_;
	D2DView::ComPtr<ID2D1LinearGradientBrush> plotBg_;
	D2DView::ComPtr<ID2D1LinearGradientBrush> specFill_;
};

} // namespace Madoi
