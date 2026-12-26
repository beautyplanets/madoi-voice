// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "editorview.h"

#include "theme.h"
#include "util.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include "lang.h"

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Madoi;

namespace Loudness {

namespace {
constexpr double kTopLufs = 0.0, kBottomLufs = -42.0;
struct TargetDef
{
	double lufs;
	const wchar_t* label;
};
const TargetDef kTargetDefs[] = {{-14.0, Madoi::tr (L"-14 動画", L"-14 Video")}, {-16.0, Madoi::tr (L"-16 配信", L"-16 Streaming")}, {-23.0, Madoi::tr (L"-23 放送", L"-23 Broadcast")}};
const D2D1_COLOR_F kOk = Theme::Ok;
const D2D1_COLOR_F kLoud = Theme::TooLoud;
const D2D1_COLOR_F kBand = Theme::OkFill;

D2D1_COLOR_F colorFor (double v, double target)
{
	if (v <= -69.9)
		return Theme::LabelDim;
	if (std::fabs (v - target) <= 1.0)
		return kOk;
	return v > target ? kLoud : Theme::Label;
}

void formatLufs (wchar_t* buf, int n, double v)
{
	if (v <= -69.9)
		swprintf (buf, n, L"−∞");
	else
		swprintf (buf, n, L"%.1f", v);
}
} // namespace

EditorView::EditorView (Controller* controller)
: D2DView (kDefaultWidth, kDefaultHeight, kMinWidth, kMinHeight), controller_ (controller)
{
	if (controller_)
		controller_->addRef ();
	targetKnob_.setup (kParamTarget, Madoi::tr (L"目標", L"Target"), 0.0);
	for (int i = 0; i < kHistory; ++i)
		histS_[i] = histM_[i] = -70.0f;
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

EditorView::Layout EditorView::computeLayout () const
{
	Layout l;
	l.width = widthDip ();
	l.height = heightDip ();
	l.panelLeft = l.width - OutputPanel::kWidth;
	l.ctrlTop = l.height - 96.0f;
	l.numLeft = 16.0f;
	l.numRight = 280.0f;
	l.left = l.numRight + 50.0f;
	l.top = 20.0f;
	l.right = std::max (l.left + 40.0f, l.panelLeft - 16.0f);
	l.bottom = std::max (l.top + 40.0f, l.ctrlTop - 26.0f);
	panel_.setBounds (l.panelLeft, l.width, 32.0f, l.height - 28.0f, l.height);
	return l;
}

D2D1_RECT_F EditorView::targetRect (const Layout& l, int k) const
{
	const float x = 110.0f + k * 112.0f, y = l.ctrlTop + 36.0f;
	return D2D1::RectF (x, y, x + 104.0f, y + 26.0f);
}

D2D1_RECT_F EditorView::resetRect (const Layout& l) const
{
	const float x = 110.0f + kTargets * 112.0f + 24.0f, y = l.ctrlTop + 36.0f;
	return D2D1::RectF (x, y, x + 120.0f, y + 26.0f);
}

float EditorView::lufsToY (const Layout& l, double v) const
{
	const double t = (kTopLufs - std::clamp (v, kBottomLufs, kTopLufs)) / (kTopLufs - kBottomLufs);
	return l.top + static_cast<float> (t) * (l.bottom - l.top);
}

//------------------------------------------------------------------------------
void EditorView::onFrame (double dt)
{
	computeLayout ();
	SharedState* s = controller_ ? controller_->shared () : nullptr;
	panel_.update (dt, s, controller_ && controller_->clipAutoClear ());
	if (!s)
		return;
	auto lufs = [] (float v) { return v > 0.0f ? static_cast<double> (v) - kOffset : -70.0; };
	// 値が来ていない(処理が止まっている)間は、前の値のまま
	if (const float v = s->extra[kExtraMomentary].take (); v > 0.0f)
		momentary_ = std::max (-70.0, lufs (v));
	if (const float v = s->extra[kExtraShortTerm].take (); v > 0.0f)
		shortTerm_ = std::max (-70.0, lufs (v));
	if (const float v = s->extra[kExtraIntegrated].take (); v > 0.0f)
		integrated_ = std::max (-70.0, lufs (v));
	if (const float v = s->extra[kExtraLra].take (); v > 0.0f)
		lra_ = v;
	if (const float v = s->extra[kExtraTruePeakMax].take (); v > 0.0f)
		tpMax_ = lufs (v);
	s->extra[kExtraTruePeak].take ();
	if (const float v = s->extra[kExtraSeconds].take (); v > 0.0f)
		seconds_ = v;

	histAcc_ += std::min (dt, 0.5);
	while (histAcc_ >= 0.1)
	{
		histAcc_ -= 0.1;
		histS_[histPos_] = static_cast<float> (shortTerm_);
		histM_[histPos_] = static_cast<float> (momentary_);
		histPos_ = (histPos_ + 1) % kHistory;
	}
}

//------------------------------------------------------------------------------
void EditorView::draw ()
{
	const Layout l = computeLayout ();
	fillRect (D2D1::RectF (0, 0, l.width, l.height), Theme::Background);
	if (controller_)
	{
		drawNumbers (l);
		drawHistory (l);
		drawControls (l);
	}
	panel_.draw (*this, controller_ ? controller_->outputGainDb () : 0.0);
}

void EditorView::drawNumbers (const Layout& l)
{
	const double target = controller_->plain (kParamTarget);
	wchar_t buf[64];
	float y = l.top;
	auto bigLine = [&] (const wchar_t* label, double v, const wchar_t* note) {
		drawText (label, l.numLeft, y, l.numRight, y + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
		          Theme::LabelDim);
		formatLufs (buf, 64, v);
		drawText (buf, l.numLeft, y + 16.0f, l.numRight - 70.0f, y + 56.0f, readoutFormat (),
		          DWRITE_TEXT_ALIGNMENT_TRAILING, colorFor (v, target));
		drawText (note, l.numRight - 66.0f, y + 30.0f, l.numRight, y + 50.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
		y += 64.0f;
	};
	bigLine (Madoi::tr (L"短期(3 秒)", L"Short-term (3 s)"), shortTerm_, L"LUFS");
	bigLine (Madoi::tr (L"統合(リセットから)", L"Integrated (since reset)"), integrated_, L"LUFS");

	auto rowLine = [&] (const wchar_t* label, const wchar_t* value, D2D1_COLOR_F c) {
		drawText (label, l.numLeft, y, l.numLeft + 150.0f, y + 20.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
		          Theme::LabelDim);
		drawText (value, l.numLeft + 150.0f, y, l.numRight, y + 20.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING, c);
		y += 22.0f;
	};
	wchar_t v[64];
	formatLufs (v, 64, momentary_);
	swprintf (buf, 64, L"%ls LUFS", v);
	rowLine (Madoi::tr (L"瞬時(0.4 秒)", L"Momentary (0.4 s)"), buf, colorFor (momentary_, target));
	swprintf (buf, 64, L"%.1f LU", lra_);
	rowLine (Madoi::tr (L"ラウドネスレンジ(LRA)", L"Loudness range (LRA)"), buf, Theme::Label);
	if (tpMax_ <= -199.0)
		swprintf (buf, 64, L"−∞ dBTP");
	else
		swprintf (buf, 64, L"%.1f dBTP", tpMax_);
	rowLine (Madoi::tr (L"トゥルーピークの最大", L"True peak max"), buf, tpMax_ > -1.0 ? kLoud : Theme::Label);
	const int sec = static_cast<int> (seconds_);
	swprintf (buf, 64, L"%d:%02d:%02d", sec / 3600, (sec / 60) % 60, sec % 60);
	rowLine (Madoi::tr (L"計測時間", L"Elapsed"), buf, Theme::Label);
	y += 6.0f;
	if (integrated_ > -69.9)
	{
		const double d = target - integrated_;
		swprintf (buf, 64, L"%+.1f dB", d);
		drawText (Madoi::tr (L"統合を目標にするには、出力を", L"To reach the target, change output by"), l.numLeft, y, l.numRight, y + 20.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
		drawText (buf, l.numLeft, y + 18.0f, l.numRight, y + 40.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
		          std::fabs (d) <= 1.0 ? kOk : Theme::Label);
	}
}

void EditorView::drawHistory (const Layout& l)
{
	const D2D1_RECT_F r = D2D1::RectF (l.left, l.top, l.right, l.bottom);
	fillRect (r, Theme::PlotBottom);
	wchar_t buf[32];
	for (int v = 0; v >= -42; v -= 6)
	{
		const float y = lufsToY (l, v);
		line (l.left, y, l.right, y, Theme::GridMinor);
		swprintf (buf, 32, L"%d", v);
		drawText (buf, l.left - 40.0f, y - 8.0f, l.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::LabelDim);
	}
	for (int m = 1; m < 3; ++m)
	{
		const float x = l.right - (l.right - l.left) * m / 3.0f;
		line (x, l.top, x, l.bottom, Theme::GridMinor);
		swprintf (buf, 32, Madoi::tr (L"-%d 分", L"-%d min"), m);
		drawText (buf, x - 30.0f, l.bottom + 3.0f, x + 30.0f, l.bottom + 19.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	}
	drawText (Madoi::tr (L"今", L"Now"), l.right - 30.0f, l.bottom + 3.0f, l.right, l.bottom + 19.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::LabelDim);

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	const double target = controller_->plain (kParamTarget);
	fillRect (D2D1::RectF (l.left, lufsToY (l, target + 1.0), l.right, lufsToY (l, target - 1.0)), kBand);
	const float yt = lufsToY (l, target);
	line (l.left, yt, l.right, yt, kOk, 1.5f);
	auto curve = [&] (const float* h, D2D1_COLOR_F c, float w) {
		std::vector<D2D1_POINT_2F> pts;
		pts.reserve (kHistory);
		for (int i = 0; i < kHistory; ++i)
		{
			const float v = h[(histPos_ + i) % kHistory];
			const float x = l.left + (l.right - l.left) * i / (kHistory - 1.0f);
			pts.push_back (D2D1::Point2F (x, lufsToY (l, v)));
		}
		strokePolyline (pts, c, w);
	};
	D2D1_COLOR_F dim = Theme::Label;
	dim.a = 0.35f;
	curve (histM_, dim, 1.0f);
	curve (histS_, Theme::Accent, 2.0f);
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);
	swprintf (buf, 32, Madoi::tr (L"目標 %.1f", L"Target %.1f"), target);
	drawText (buf, l.right - 120.0f, yt - 20.0f, l.right - 6.0f, yt - 4.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
	          kOk);
	drawText (Madoi::tr (L"直近 3 分(太線 = 短期、薄線 = 瞬時、帯 = 目標 ±1)", L"Last 3 min (thick = short-term, thin = momentary, band = target ±1)"), l.left + 6.0f, l.top + 4.0f, l.right - 130.0f,
	          l.top + 22.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
}

void EditorView::drawControls (const Layout& l)
{
	fillRect (D2D1::RectF (0.0f, l.ctrlTop, l.panelLeft, l.height), Theme::PanelBackground);
	line (0.0f, l.ctrlTop, l.panelLeft, l.ctrlTop, Theme::GridMajor);
	targetKnob_.setCenter (56.0f, l.ctrlTop + 50.0f);
	targetKnob_.draw (*this, controller_, Theme::Accent);
	const double target = controller_->plain (kParamTarget);
	for (int k = 0; k < kTargets; ++k)
		drawButton (*this, targetRect (l, k), kTargetDefs[k].label, std::fabs (target - kTargetDefs[k].lufs) < 0.05);
	drawButton (*this, resetRect (l), Madoi::tr (L"リセット", L"Reset"), false);
	drawText (Madoi::tr (L"統合・LRA・最大を消す", L"Clears integrated/LRA/max"), resetRect (l).left, resetRect (l).bottom + 2.0f, resetRect (l).right + 60.0f,
	          resetRect (l).bottom + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
}

//------------------------------------------------------------------------------
bool EditorView::onWheelNotches (float notches, bool, bool shift)
{
	computeLayout ();
	if (panel_.wheel (mouseX_, mouseY_, notches, shift, controller_))
		return true;
	return targetKnob_.wheel (mouseX_, mouseY_, notches, shift, controller_);
}

LRESULT EditorView::handleMessage (UINT msg, WPARAM wp, LPARAM lp)
{
	switch (msg)
	{
		case WM_MOUSEMOVE:
		{
			trackMouse (lp);
			const bool shift = (wp & MK_SHIFT) != 0;
			if (panel_.knobDragging ())
				panel_.mouseMove (mouseY_, shift, controller_);
			else if (targetKnob_.dragging ())
				targetKnob_.mouseMove (mouseY_, shift, controller_);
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
			if (panel_.mouseDown (mouseX_, mouseY_, controller_))
			{
				if (panel_.knobDragging ())
					SetCapture (hwnd_);
				return 0;
			}
			for (int k = 0; k < kTargets; ++k)
				if (inRect (targetRect (l, k), mouseX_, mouseY_))
				{
					controller_->setPlain (kParamTarget, kTargetDefs[k].lufs);
					return 0;
				}
			if (inRect (resetRect (l), mouseX_, mouseY_))
			{
				controller_->requestReset ();
				integrated_ = -70.0;
				lra_ = 0.0;
				tpMax_ = -200.0;
				seconds_ = 0.0;
				return 0;
			}
			if (targetKnob_.mouseDown (mouseX_, mouseY_, controller_))
				SetCapture (hwnd_);
			return 0;
		}
		case WM_LBUTTONUP:
		{
			bool handled = panel_.mouseUp (controller_);
			if (targetKnob_.dragging ())
				handled = targetKnob_.mouseUp (controller_);
			if (handled && GetCapture () == hwnd_)
				ReleaseCapture ();
			return 0;
		}
		case WM_CAPTURECHANGED:
			targetKnob_.cancelDrag (controller_);
			panel_.cancelDrag (controller_);
			return 0;
		case WM_LBUTTONDBLCLK:
			if (!controller_)
				return 0;
			if (!panel_.doubleClick (mouseX_, mouseY_, controller_))
				targetKnob_.doubleClick (mouseX_, mouseY_, controller_);
			return 0;
		case WM_SETCURSOR:
			if (LOWORD (lp) == HTCLIENT)
			{
				const Layout l = computeLayout ();
				LPCWSTR id = IDC_ARROW;
				if (panel_.knobDragging () || panel_.hitKnob (mouseX_, mouseY_) || targetKnob_.dragging () ||
				    targetKnob_.hit (mouseX_, mouseY_))
					id = IDC_SIZENS;
				else
				{
					bool onButton = inRect (resetRect (l), mouseX_, mouseY_);
					for (int k = 0; k < kTargets; ++k)
						onButton = onButton || inRect (targetRect (l, k), mouseX_, mouseY_);
					if (onButton)
						id = IDC_HAND;
				}
				SetCursor (LoadCursorW (nullptr, id));
				return TRUE;
			}
			break;
		default: break;
	}
	return D2DView::handleMessage (msg, wp, lp);
}

} // namespace Loudness
