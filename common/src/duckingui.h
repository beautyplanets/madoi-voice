// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "d2dview.h"
#include "ducker.h"
#include "lang.h"
#include "theme.h"
#include "widgets.h"

#include <algorithm>
#include <cwchar>

namespace Madoi {

//------------------------------------------------------------------------------
// ダッキングの段(Reverb と Delay で同じ配置・同じ見た目)
//  左に見出し、ノブ 3 つ(量・敏感さ・戻り)、右に「歌っている」ランプと、今下げている量の棒(0〜12dB)
//  r はこの段の場所(高さ kDuckStripHeight)。ノブは呼ぶ側が持ち、duckKnobCenter の位置に置く
//------------------------------------------------------------------------------
static constexpr float kDuckStripHeight = 96.0f;

inline D2D1_POINT_2F duckKnobCenter (const D2D1_RECT_F& r, int i)
{
	return D2D1::Point2F (r.left + 150.0f + i * 84.0f, r.top + 52.0f);
}

inline void drawDuckingStrip (D2DView& v, const D2D1_RECT_F& r, ParamKnob* knobs[3], Steinberg::Vst::EditController* controller,
                              float duckDb, bool singing, bool enabled)
{
	v.fillRect (r, Theme::PanelBackground);
	v.line (r.left, r.top, r.right, r.top, Theme::GridMajor);
	v.drawText (tr (L"ダッキング", L"Ducking"), r.left + 16.0f, r.top + 8.0f, r.left + 120.0f, r.top + 26.0f, v.readoutFormat (),
	            DWRITE_TEXT_ALIGNMENT_LEADING, Theme::Label);
	v.drawText (tr (L"歌っている間だけ\n響きを下げる", L"Lower the wet signal\nwhile singing"), r.left + 16.0f, r.top + 32.0f,
	            r.left + 120.0f, r.top + 70.0f, v.labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	for (int i = 0; i < 3; ++i)
	{
		knobs[i]->setCenter (duckKnobCenter (r, i).x, duckKnobCenter (r, i).y);
		knobs[i]->draw (v, controller, enabled ? Theme::Accent : Theme::KnobTrack);
	}
	// 歌っているランプ
	const float lx = duckKnobCenter (r, 2).x + 70.0f, ly = r.top + 24.0f;
	const D2D1_COLOR_F on = {0.36f, 0.86f, 0.56f, 1.0f}, off = {0.22f, 0.20f, 0.34f, 1.0f};
	v.brush ()->SetColor (singing ? on : off);
	v.rt ()->FillEllipse (D2D1::Ellipse (D2D1::Point2F (lx, ly), 7.0f, 7.0f), v.brush ());
	v.drawText (tr (L"歌っている", L"Singing"), lx + 14.0f, ly - 8.0f, lx + 140.0f, ly + 8.0f, v.labelFormat (),
	            DWRITE_TEXT_ALIGNMENT_LEADING, singing ? Theme::Label : Theme::LabelDim);
	// 下げている量
	const float mx0 = lx - 7.0f, mx1 = std::max (mx0 + 80.0f, r.right - 16.0f), my0 = r.top + 56.0f, my1 = my0 + 10.0f;
	v.fillRect (D2D1::RectF (mx0, my0, mx1, my1), Theme::PlotBottom);
	const float k = std::clamp (duckDb / static_cast<float> (kDuckMaxDb), 0.0f, 1.0f);
	const D2D1_COLOR_F bar = {1.00f, 0.42f, 0.72f, 0.85f};
	if (k > 0.0f)
		v.fillRect (D2D1::RectF (mx0, my0, mx0 + (mx1 - mx0) * k, my1), bar);
	wchar_t buf[120];
	swprintf (buf, 120, tr (L"下げている量 -%.1f dB", L"Ducking -%.1f dB"), duckDb);
	v.drawText (buf, mx0, my0 - 20.0f, mx1, my0 - 4.0f, v.labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::Label);
	for (int db = 0; db <= 12; db += 6)
	{
		const float x = mx0 + (mx1 - mx0) * db / 12.0f;
		swprintf (buf, 120, L"%d", db);
		v.drawText (buf, x - 12.0f, my1 + 2.0f, x + 12.0f, my1 + 16.0f, v.labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
		            Theme::LabelDim);
	}
}

} // namespace Madoi
