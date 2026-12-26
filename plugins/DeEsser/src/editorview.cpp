// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "editorview.h"

#include "dsp.h"
#include "theme.h"
#include "util.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include "lang.h"

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Madoi;

namespace DeEsser {

namespace {
constexpr float kMaxShownReduction = 24.0f;   // 下げ幅の目盛りの範囲(dB)
constexpr float kLevelTop = 0.0f, kLevelBottom = -60.0f;
constexpr double kGraphMinHz = 1000.0, kGraphMaxHz = 20000.0;
const D2D1_COLOR_F kBandFill = Theme::AccentFill;
const D2D1_COLOR_F kBandEdge = Theme::AccentEdge;
const D2D1_COLOR_F kWarn = Theme::Warn;
} // namespace

EditorView::EditorView (Controller* controller)
: D2DView (kDefaultWidth, kDefaultHeight, kMinWidth, kMinHeight), controller_ (controller)
{
	if (controller_)
		controller_->addRef ();
	knobs_[0].setup (kParamFreq, Madoi::tr (L"周波数", L"Frequency"));
	knobs_[1].setup (kParamWidth, Madoi::tr (L"幅(ベル)", L"Width (bell)"));
	knobs_[2].setup (kParamThreshold, Madoi::tr (L"しきい値", L"Threshold"));
	knobs_[3].setup (kParamRange, Madoi::tr (L"最大の下げ幅", L"Max reduction"));
	knobs_[4].setup (kParamRelease, Madoi::tr (L"戻り", L"Release"));
	choices_ = {
	    {kParamShape, Madoi::tr (L"帯域の形", L"Band shape"), {Madoi::tr (L"ベル", L"Bell"), Madoi::tr (L"ハイ", L"High")}},
	    {kParamMode, Madoi::tr (L"下げ方", L"Mode"), {Madoi::tr (L"帯域だけ", L"Band only"), Madoi::tr (L"全体", L"Wideband")}},
	    {kParamDetect, Madoi::tr (L"検出", L"Detect"), {Madoi::tr (L"絶対", L"Absolute"), Madoi::tr (L"相対", L"Relative")}},
	    {kParamListen, Madoi::tr (L"試聴", L"Listen"), {Madoi::tr (L"オフ", L"Off"), Madoi::tr (L"削った音", L"Removed"), Madoi::tr (L"検出帯域", L"Detect band")}},
	};
}

EditorView::~EditorView ()
{
	destroyWindow ();
	if (controller_)
	{
		controller_->release ();
		controller_ = nullptr;
	}
}

//------------------------------------------------------------------------------
// 配置
//------------------------------------------------------------------------------
EditorView::Layout EditorView::computeLayout () const
{
	Layout l;
	l.width = widthDip ();
	l.height = heightDip ();
	l.panelLeft = l.width - OutputPanel::kWidth;
	l.meterRight = l.panelLeft - 8.0f;
	l.meterLeft = l.meterRight - 104.0f;
	l.left = 44.0f;
	l.top = 32.0f;
	l.right = std::max (l.left + 10.0f, l.meterLeft - 16.0f);
	l.ctrlTop = l.height - 132.0f;
	l.bottom = std::max (l.top + 10.0f, l.ctrlTop - 26.0f);
	panel_.setBounds (l.panelLeft, l.width, l.top, l.height - 28.0f, l.height);
	return l;
}

bool EditorView::inGraph (const Layout& l, float x, float y) const
{
	return x >= l.left && x <= l.right && y >= l.top && y <= l.bottom;
}

float EditorView::freqToX (const Layout& l, double hz) const
{
	const double t = std::log (hz / kGraphMinHz) / std::log (kGraphMaxHz / kGraphMinHz);
	return l.left + static_cast<float> (t) * (l.right - l.left);
}

double EditorView::xToFreq (const Layout& l, float x) const
{
	const double t = (x - l.left) / (l.right - l.left);
	return kGraphMinHz * std::pow (kGraphMaxHz / kGraphMinHz, t);
}

D2D1_RECT_F EditorView::levelMeterRect (const Layout& l) const
{
	return D2D1::RectF (l.meterLeft + 14.0f, l.top + 22.0f, l.meterLeft + 34.0f, l.ctrlTop - 26.0f);
}

D2D1_RECT_F EditorView::reductionMeterRect (const Layout& l) const
{
	return D2D1::RectF (l.meterLeft + 68.0f, l.top + 22.0f, l.meterLeft + 88.0f, l.ctrlTop - 26.0f);
}

D2D1_RECT_F EditorView::choiceRect (const Layout& l, int group, int option) const
{
	const float x0 = l.left + 5 * 86.0f + 70.0f;
	const float y0 = l.ctrlTop + 10.0f + group * 29.0f;
	const float w = 68.0f;
	return D2D1::RectF (x0 + option * (w + 4.0f), y0, x0 + option * (w + 4.0f) + w, y0 + 23.0f);
}

float EditorView::levelToY (const D2D1_RECT_F& r, double db) const
{
	const double t = (kLevelTop - db) / (kLevelTop - kLevelBottom);
	return r.top + static_cast<float> (std::clamp (t, 0.0, 1.0)) * (r.bottom - r.top);
}

double EditorView::yToLevel (const D2D1_RECT_F& r, float y) const
{
	const double t = (y - r.top) / (r.bottom - r.top);
	return kLevelTop - t * (kLevelTop - kLevelBottom);
}

float EditorView::reductionToY (float top, float bottom, double db) const
{
	const double t = std::clamp (db / kMaxShownReduction, 0.0, 1.0);
	return top + static_cast<float> (t) * (bottom - top);
}

void EditorView::bandEdges (double& lo, double& hi)
{
	const double f = controller_->plain (kParamFreq);
	if (controller_->index (kParamShape) == kShapeBell)
	{
		const double half = std::pow (2.0, controller_->plain (kParamWidth) * 0.5);
		lo = f / half;
		hi = f * half;
	}
	else
	{
		lo = f;
		hi = 22000.0;
	}
}

//------------------------------------------------------------------------------
// 毎フレームの更新
//------------------------------------------------------------------------------
void EditorView::onFrame (double dt)
{
	computeLayout ();
	SharedState* s = controller_ ? controller_->shared () : nullptr;
	panel_.update (dt, s, controller_ && controller_->clipAutoClear ());

	float red = 0.0f, lev = 0.0f;
	if (s)
	{
		red = s->extra[kExtraReduction].take ();
		lev = s->extra[kExtraLevel].take ();
	}
	// 上がるのは即時、下がるのは 1 秒で 30dB(コンプのメーターと同じ見え方)
	const double fall = 30.0 * dt;
	reduction_ = std::max (static_cast<double> (red), reduction_ - fall);
	const double levDb = lev > 0.0f ? lev - kLevelOffset : -120.0;
	level_ = std::max (levDb, level_ - fall);
	holdAge_ += dt;
	if (red >= holdReduction_ || holdAge_ > 1.5)
	{
		holdReduction_ = std::max (static_cast<double> (red), holdAge_ > 1.5 ? reduction_ : holdReduction_);
		holdAge_ = red >= holdReduction_ ? 0.0 : holdAge_;
	}
}

//------------------------------------------------------------------------------
// 描画
//------------------------------------------------------------------------------
void EditorView::draw ()
{
	const Layout l = computeLayout ();
	fillRect (D2D1::RectF (0, 0, l.width, l.height), Theme::Background);
	if (controller_)
	{
		drawGraph (l);
		drawMeters (l);
		drawControls (l);
		drawReadout (l);
	}
	panel_.draw (*this, controller_ ? controller_->outputGainDb () : 0.0);

	if (!controller_ || !controller_->shared ())
		drawText (Madoi::tr (L"音声入力を待っています", L"Waiting for audio input"), l.left, l.top, l.right, l.bottom, messageFormat (),
		          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
}

// 帯域グラフ: 1k〜20kHz。検出・抑制する帯域を色付きで、いまの下げ幅を 0dB から下向きに塗る
void EditorView::drawGraph (const Layout& l)
{
	const D2D1_RECT_F r = D2D1::RectF (l.left, l.top, l.right, l.bottom);
	fillRect (r, Theme::PlotBottom);
	wchar_t buf[32];

	// 目盛り
	for (double hz : {1000.0, 2000.0, 3000.0, 5000.0, 7000.0, 10000.0, 15000.0, 20000.0})
	{
		const float x = freqToX (l, hz);
		line (x, l.top, x, l.bottom, Theme::GridMinor);
		swprintf (buf, 32, L"%gk", hz / 1000.0);
		drawText (buf, x - 20.0f, l.bottom + 3.0f, x + 20.0f, l.bottom + 19.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	}
	for (int db = 0; db <= 24; db += 6)
	{
		const float y = reductionToY (l.top, l.bottom, db);
		line (l.left, y, l.right, y, db == 0 ? Theme::ZeroLine : Theme::GridMinor);
		swprintf (buf, 16, db == 0 ? L"0" : L"-%d", db);
		drawText (buf, 0.0f, y - 8.0f, l.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::LabelDim);
	}
	drawText (Madoi::tr (L"下げ幅", L"GR"), 0.0f, l.top - 20.0f, l.left + 40.0f, l.top - 4.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);

	// 帯域
	double lo, hi;
	bandEdges (lo, hi);
	const float x0 = freqToX (l, lo), x1 = freqToX (l, hi);
	fillRect (D2D1::RectF (x0, l.top, x1, l.bottom), kBandFill);
	line (x0, l.top, x0, l.bottom, kBandEdge);
	if (controller_->index (kParamShape) == kShapeBell)
		line (x1, l.top, x1, l.bottom, kBandEdge);
	const float xc = freqToX (l, controller_->plain (kParamFreq));
	line (xc, l.top, xc, l.bottom, drag_ == Drag::Freq ? Theme::PointHot : kBandEdge, 1.5f);

	// 最大の下げ幅(この線より下へは下がらない)
	const float yRange = reductionToY (l.top, l.bottom, controller_->plain (kParamRange));
	line (l.left, yRange, l.right, yRange, Theme::LabelDim, 1.0f);

	// いまの下げ幅の特性(0dB から下向きに塗る)
	Params p;
	p.freq = controller_->plain (kParamFreq);
	p.width = controller_->plain (kParamWidth);
	p.shape = controller_->index (kParamShape);
	p.mode = controller_->index (kParamMode);
	const double sr = controller_->shared () ? controller_->shared ()->sampleRate.load () : 48000.0;
	const double gain = std::pow (10.0, -reduction_ / 20.0);
	std::vector<D2D1_POINT_2F> pts;
	for (float x = l.left; x <= l.right + 1.0f; x += 2.0f)
	{
		const double db = responseDb (xToFreq (l, std::min (x, l.right)), p, gain, sr);
		pts.push_back (D2D1::Point2F (x, reductionToY (l.top, l.bottom, -db)));
	}
	if (reduction_ > 0.05)
	{
		std::vector<D2D1_POINT_2F> poly;
		poly.push_back (D2D1::Point2F (l.left, l.top));
		poly.insert (poly.end (), pts.begin (), pts.end ());
		poly.push_back (D2D1::Point2F (pts.back ().x, l.top));
		ComPtr<ID2D1PathGeometry> geo;
		if (SUCCEEDED (d2d ()->CreatePathGeometry (&geo)))
		{
			ComPtr<ID2D1GeometrySink> sink;
			if (SUCCEEDED (geo->Open (&sink)))
			{
				sink->BeginFigure (poly[0], D2D1_FIGURE_BEGIN_FILLED);
				sink->AddLines (poly.data () + 1, static_cast<UINT32> (poly.size () - 1));
				sink->EndFigure (D2D1_FIGURE_END_CLOSED);
				sink->Close ();
				D2D1_COLOR_F c = Theme::Reduction;
				c.a = 0.45f;
				brush ()->SetColor (c);
				rt ()->FillGeometry (geo.Get (), brush ());
			}
		}
	}
	strokePolyline (pts, Theme::Reduction, 2.0f);

	if (hover_ && drag_ == Drag::None && inGraph (l, mouseX_, mouseY_))
		line (mouseX_, l.top, mouseX_, l.bottom, Theme::Cursor);
	rt_->PopAxisAlignedClip ();

	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);
}

void EditorView::drawMeters (const Layout& l)
{
	const bool relative = controller_->index (kParamDetect) == kDetectRelative;
	const double thr = controller_->plain (kParamThreshold);
	wchar_t buf[32];

	// 検出レベル(しきい値の線付き)
	const D2D1_RECT_F a = levelMeterRect (l);
	drawText (relative ? Madoi::tr (L"検出(相対)", L"Detect (relative)") : Madoi::tr (L"検出", L"Detect"), a.left - 14.0f, l.top - 2.0f, a.right + 22.0f, l.top + 16.0f,
	          labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	fillRect (a, Theme::MeterBack);
	const float yLev = levelToY (a, level_);
	const float yThr = levelToY (a, thr);
	if (level_ > kLevelBottom)
	{
		fillRect (D2D1::RectF (a.left, std::max (yLev, yThr), a.right, a.bottom), Theme::MeterLow);
		if (yLev < yThr)
			fillRect (D2D1::RectF (a.left, yLev, a.right, yThr), Theme::Reduction);
	}
	for (int db = -10; db > kLevelBottom; db -= 10)
	{
		const float y = levelToY (a, db);
		line (a.left - 4.0f, y, a.left, y, Theme::GridMajor);
		swprintf (buf, 32, L"%d", db);
		drawText (buf, a.left - 40.0f, y - 7.0f, a.left - 5.0f, y + 7.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::LabelDim);
	}
	// しきい値(ドラッグできる三角つきの線)
	const D2D1_COLOR_F tc = drag_ == Drag::Threshold ? Theme::PointHot : Theme::Accent;
	line (a.left - 6.0f, yThr, a.right + 6.0f, yThr, tc, 2.0f);
	fillRect (D2D1::RectF (a.right + 2.0f, yThr - 4.0f, a.right + 8.0f, yThr + 4.0f), tc);
	swprintf (buf, 32, L"%.1f", thr);
	drawText (buf, a.left - 14.0f, a.bottom + 2.0f, a.right + 22.0f, a.bottom + 18.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::Accent);

	// 下げ幅(上から下へ伸びる)
	const D2D1_RECT_F b = reductionMeterRect (l);
	drawText (Madoi::tr (L"下げ幅", L"GR"), b.left - 16.0f, l.top - 2.0f, b.right + 16.0f, l.top + 16.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	fillRect (b, Theme::MeterBack);
	const float yRed = reductionToY (b.top, b.bottom, reduction_);
	if (reduction_ > 0.05)
		fillRect (D2D1::RectF (b.left, b.top, b.right, yRed), Theme::Reduction);
	if (holdReduction_ > 0.05)
	{
		const float yHold = reductionToY (b.top, b.bottom, holdReduction_);
		line (b.left, yHold, b.right, yHold, Theme::MeterHold, 2.0f);
	}
	const float yRange = reductionToY (b.top, b.bottom, controller_->plain (kParamRange));
	line (b.left - 3.0f, yRange, b.right + 3.0f, yRange, Theme::LabelDim, 1.0f);
	for (int db = 6; db < 24; db += 6)
	{
		const float y = reductionToY (b.top, b.bottom, db);
		line (b.right, y, b.right + 4.0f, y, Theme::GridMajor);
	}
	swprintf (buf, 32, L"-%.1f", reduction_);
	drawText (buf, b.left - 16.0f, b.bottom + 2.0f, b.right + 16.0f, b.bottom + 18.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::Reduction);
}

void EditorView::drawControls (const Layout& l)
{
	fillRect (D2D1::RectF (0.0f, l.ctrlTop, l.panelLeft, l.height), Theme::PanelBackground);
	line (0.0f, l.ctrlTop, l.panelLeft, l.ctrlTop, Theme::GridMajor);
	const float cy = l.ctrlTop + 66.0f;
	for (int i = 0; i < 5; ++i)
	{
		knobs_[i].setCenter (l.left + 30.0f + i * 86.0f, cy);
		// 幅はベルのときだけ効く
		const bool active = i != 1 || controller_->index (kParamShape) == kShapeBell;
		knobs_[i].draw (*this, controller_, active ? Theme::Accent : Theme::KnobTrack);
	}
	for (size_t g = 0; g < choices_.size (); ++g)
	{
		const Choice& c = choices_[g];
		const int cur = controller_->index (c.id);
		const D2D1_RECT_F first = choiceRect (l, static_cast<int> (g), 0);
		drawText (c.label, first.left - 70.0f, first.top, first.left - 8.0f, first.bottom, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::LabelDim);
		for (size_t k = 0; k < c.options.size (); ++k)
			drawButton (*this, choiceRect (l, static_cast<int> (g), static_cast<int> (k)), c.options[k],
			            static_cast<int> (k) == cur);
	}
}

void EditorView::drawReadout (const Layout& l)
{
	wchar_t buf[128];
	if (controller_->index (kParamListen) != kListenOff)
	{
		const wchar_t* t = controller_->index (kParamListen) == kListenRemoved ? Madoi::tr (L"試聴中: 削った音", L"Listening: removed signal") : Madoi::tr (L"試聴中: 検出帯域", L"Listening: detect band");
		drawText (t, l.right - 240.0f, 6.0f, l.right, 26.0f, readoutFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING, kWarn);
	}
	if (hover_ && inGraph (l, mouseX_, mouseY_))
	{
		const double hz = xToFreq (l, mouseX_);
		wchar_t f[32], n[32];
		formatFreq (f, 32, hz);
		formatNote (n, 32, hz, false);
		swprintf (buf, 128, L"%ls   %ls", f, n);
		drawText (buf, l.left, 6.0f, l.left + 300.0f, 26.0f, readoutFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
		          Theme::Label);
	}
	else if (drag_ == Drag::Freq)
	{
		paramText (controller_, kParamFreq, buf, 128);
		drawText (buf, l.left, 6.0f, l.left + 300.0f, 26.0f, readoutFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
		          Theme::PointHot);
	}
}

//------------------------------------------------------------------------------
// 操作
//------------------------------------------------------------------------------
ParamKnob* EditorView::knobAt (float x, float y)
{
	for (auto& k : knobs_)
		if (k.hit (x, y))
			return &k;
	return nullptr;
}

ParamKnob* EditorView::draggingKnob ()
{
	for (auto& k : knobs_)
		if (k.dragging ())
			return &k;
	return nullptr;
}

void EditorView::cancelDrags ()
{
	for (auto& k : knobs_)
		k.cancelDrag (controller_);
	panel_.cancelDrag (controller_);
	if (drag_ == Drag::Freq && controller_)
		controller_->endEdit (kParamFreq);
	if (drag_ == Drag::Threshold && controller_)
		controller_->endEdit (kParamThreshold);
	drag_ = Drag::None;
}

bool EditorView::onWheelNotches (float notches, bool ctrl, bool shift)
{
	computeLayout ();
	if (panel_.wheel (mouseX_, mouseY_, notches, shift, controller_))
		return true;
	if (ParamKnob* k = knobAt (mouseX_, mouseY_))
		return k->wheel (mouseX_, mouseY_, notches, shift, controller_);
	const Layout l = computeLayout ();
	// 検出メーターの上: しきい値を 0.5dB ずつ(Shift で 0.1dB)
	const D2D1_RECT_F a = levelMeterRect (l);
	if (controller_ && mouseX_ >= a.left - 20.0f && mouseX_ <= a.right + 20.0f && mouseY_ >= a.top && mouseY_ <= a.bottom)
	{
		controller_->setPlain (kParamThreshold, kSpecThreshold.clamp (controller_->plain (kParamThreshold) +
		                                                             notches * (shift ? 0.1 : 0.5)));
		return true;
	}
	// グラフの上: ベルの幅
	(void) ctrl;
	if (controller_ && inGraph (l, mouseX_, mouseY_) && controller_->index (kParamShape) == kShapeBell)
	{
		controller_->setPlain (kParamWidth,
		                       kSpecWidth.clamp (controller_->plain (kParamWidth) + notches * (shift ? 0.02 : 0.1)));
		return true;
	}
	return false;
}

LRESULT EditorView::handleMessage (UINT msg, WPARAM wp, LPARAM lp)
{
	switch (msg)
	{
		case WM_MOUSEMOVE:
		{
			trackMouse (lp);
			const Layout l = computeLayout ();
			const bool shift = (wp & MK_SHIFT) != 0;
			if (panel_.knobDragging ())
				panel_.mouseMove (mouseY_, shift, controller_);
			else if (ParamKnob* k = draggingKnob ())
				k->mouseMove (mouseY_, shift, controller_);
			else if (drag_ == Drag::Freq && controller_)
			{
				const double hz = kSpecFreq.clamp (xToFreq (l, std::clamp (mouseX_, l.left, l.right)));
				const double n = kSpecFreq.toNormalized (hz);
				controller_->setParamNormalized (kParamFreq, n);
				controller_->performEdit (kParamFreq, n);
			}
			else if (drag_ == Drag::Threshold && controller_)
			{
				const double db = kSpecThreshold.clamp (yToLevel (levelMeterRect (l), mouseY_));
				const double n = kSpecThreshold.toNormalized (std::round (db * 10.0) / 10.0);
				controller_->setParamNormalized (kParamThreshold, n);
				controller_->performEdit (kParamThreshold, n);
			}
			return 0;
		}

		case WM_MOUSELEAVE:
			hover_ = false;
			trackingLeave_ = false;
			return 0;

		case WM_LBUTTONDOWN:
		{
			SetFocus (hwnd_);
			trackMouse (lp);
			const Layout l = computeLayout ();
			if (!controller_)
				return 0;
			auto capture = [this] { SetCapture (hwnd_); };
			if (panel_.mouseDown (mouseX_, mouseY_, controller_))
			{
				if (panel_.knobDragging ())
					capture ();
				return 0;
			}
			if (ParamKnob* k = knobAt (mouseX_, mouseY_))
			{
				if (k->mouseDown (mouseX_, mouseY_, controller_))
					capture ();
				return 0;
			}
			for (size_t g = 0; g < choices_.size (); ++g)
				for (size_t k = 0; k < choices_[g].options.size (); ++k)
					if (inRect (choiceRect (l, static_cast<int> (g), static_cast<int> (k)), mouseX_, mouseY_))
					{
						controller_->setIndex (choices_[g].id, static_cast<int> (k));
						return 0;
					}
			// 検出メーター: しきい値をドラッグ
			const D2D1_RECT_F a = levelMeterRect (l);
			if (mouseX_ >= a.left - 20.0f && mouseX_ <= a.right + 20.0f && mouseY_ >= a.top - 6.0f &&
			    mouseY_ <= a.bottom + 6.0f)
			{
				drag_ = Drag::Threshold;
				controller_->beginEdit (kParamThreshold);
				capture ();
				SendMessageW (hwnd_, WM_MOUSEMOVE, wp, lp);
				return 0;
			}
			// グラフ: 帯域の周波数を横にドラッグ
			if (inGraph (l, mouseX_, mouseY_))
			{
				drag_ = Drag::Freq;
				controller_->beginEdit (kParamFreq);
				capture ();
				SendMessageW (hwnd_, WM_MOUSEMOVE, wp, lp);
				return 0;
			}
			return 0;
		}

		case WM_LBUTTONUP:
		{
			bool handled = panel_.mouseUp (controller_);
			if (ParamKnob* k = draggingKnob ())
				handled = k->mouseUp (controller_);
			if (drag_ == Drag::Freq)
				controller_->endEdit (kParamFreq);
			if (drag_ == Drag::Threshold)
				controller_->endEdit (kParamThreshold);
			if (drag_ != Drag::None)
				handled = true;
			drag_ = Drag::None;
			if (handled && GetCapture () == hwnd_)
				ReleaseCapture ();
			return 0;
		}

		case WM_CAPTURECHANGED:
			cancelDrags ();
			return 0;

		case WM_LBUTTONDBLCLK:
		{
			const Layout l = computeLayout ();
			if (!controller_)
				return 0;
			if (panel_.doubleClick (mouseX_, mouseY_, controller_))
				return 0;
			if (ParamKnob* k = knobAt (mouseX_, mouseY_))
			{
				k->doubleClick (mouseX_, mouseY_, controller_);
				return 0;
			}
			// 検出メーター: しきい値を初期値に
			const D2D1_RECT_F a = levelMeterRect (l);
			if (mouseX_ >= a.left - 20.0f && mouseX_ <= a.right + 20.0f && mouseY_ >= a.top && mouseY_ <= a.bottom)
				controller_->setPlain (kParamThreshold, kSpecThreshold.def);
			return 0;
		}

		case WM_SETCURSOR:
			if (LOWORD (lp) == HTCLIENT)
			{
				const Layout l = computeLayout ();
				LPCWSTR id = IDC_ARROW;
				const D2D1_RECT_F a = levelMeterRect (l);
				if (panel_.knobDragging () || panel_.hitKnob (mouseX_, mouseY_) || knobAt (mouseX_, mouseY_) ||
				    drag_ == Drag::Threshold ||
				    (mouseX_ >= a.left - 20.0f && mouseX_ <= a.right + 20.0f && mouseY_ >= a.top && mouseY_ <= a.bottom))
					id = IDC_SIZENS;
				else if (drag_ == Drag::Freq || inGraph (l, mouseX_, mouseY_))
					id = IDC_SIZEWE;
				SetCursor (LoadCursorW (nullptr, id));
				return TRUE;
			}
			break;

		default: break;
	}
	return D2DView::handleMessage (msg, wp, lp);
}

} // namespace DeEsser
