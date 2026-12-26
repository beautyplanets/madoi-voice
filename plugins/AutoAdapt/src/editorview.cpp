// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "editorview.h"
#include "lang.h"

#include "theme.h"
#include "util.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Madoi;

namespace AutoAdapt {

namespace {
constexpr float kKnobSpacing = 84.0f;
const wchar_t* const kNoteNames[12] = {L"C", L"C#", L"D", L"D#", L"E", L"F", L"F#", L"G", L"G#", L"A", L"A#", L"B"};
const D2D1_COLOR_F kGood = {0.45f, 0.86f, 0.55f, 1.0f};
const D2D1_COLOR_F kWarn = {1.00f, 0.72f, 0.30f, 1.0f};
const D2D1_COLOR_F kManualColor = {0.55f, 0.75f, 1.00f, 1.0f};

const wchar_t* modeName (int mode) { return mode == 1 ? Madoi::tr (L"マイナー", L"minor") : Madoi::tr (L"メジャー", L"major"); }

struct KnobDef
{
	ParamID id;
	const wchar_t* label;
	double origin;
};
const KnobDef kKnobDefs[] = {
    {kParamAnalysisTime, Madoi::tr (L"分析区間", L"Analysis"), 0.0},
    {kParamThreshold, Madoi::tr (L"しきい値", L"Threshold"), 0.0},
};
} // namespace

EditorView::EditorView (Controller* controller)
: D2DView (kDefaultWidth, kDefaultHeight, kMinWidth, kMinHeight), controller_ (controller)
{
	if (controller_)
		controller_->addRef ();
	for (int i = 0; i < kKnobs; ++i)
		knobs_[i].setup (kKnobDefs[i].id, kKnobDefs[i].label, kKnobDefs[i].origin);
	if (dwFactory_)
	{
		dwFactory_->CreateTextFormat (L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
		                              DWRITE_FONT_STRETCH_NORMAL, 44.0f, L"ja-jp", bigFormat_.ReleaseAndGetAddressOf ());
		if (bigFormat_)
		{
			bigFormat_->SetParagraphAlignment (DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
			bigFormat_->SetWordWrapping (DWRITE_WORD_WRAPPING_NO_WRAP);
		}
	}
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
	l.ctrlTop = l.height - 112.0f;
	panel_.setBounds (l.panelLeft, l.width, 32.0f, l.height - 28.0f, l.height);
	return l;
}

D2D1_RECT_F EditorView::keyButton (int k) const
{
	const float x = 24.0f + k * 38.0f, y = 288.0f;
	return D2D1::RectF (x, y, x + 34.0f, y + 26.0f);
}

D2D1_RECT_F EditorView::modeButton (int m) const
{
	const float x = 24.0f + 12 * 38.0f + 12.0f + m * 86.0f, y = 288.0f;
	return D2D1::RectF (x, y, x + 82.0f, y + 26.0f);
}

D2D1_RECT_F EditorView::autoManualButton (const Layout& l, int m) const
{
	const float x = 24.0f + m * 86.0f, y = l.ctrlTop + 46.0f;
	return D2D1::RectF (x, y, x + 82.0f, y + 26.0f);
}

void EditorView::onFrame (double dt)
{
	computeLayout ();
	SharedState* s = controller_ ? controller_->shared () : nullptr;
	panel_.update (dt, s, controller_ && controller_->clipAutoClear ());
	if (!s)
		return;
	const float st = s->extra[kExtraStatus].take ();
	const float det = s->extra[kExtraDetected].take ();
	const float conf = s->extra[kExtraConf].take ();
	const float prog = s->extra[kExtraProgress].take ();
	const float app = s->extra[kExtraApplied].take ();
	const float lv = s->extra[kExtraLevel].take ();
	if (st <= 0.0f) // 処理が止まっている(このフレームには届いていない)
		return;
	known_ = true;
	status_ = static_cast<int> (st - 1.0f + 0.5f);
	hasResult_ = det >= 0.9f && decodeKey (static_cast<int> (det + 0.5f), tonic_, mode_);
	conf_ = std::max (0.0, (conf - 1.0) / 100.0);
	progress_ = std::max (0.0, (prog - 1.0) / 100.0);
	appliedState_ = 0;
	if (app >= 0.9f)
	{
		const int code = static_cast<int> (app + 0.5f);
		appliedState_ = code / 100;
		decodeKey (code % 100, appliedTonic_, appliedMode_);
	}
	levelDb_ = lv > 0.0f ? lv - kOffset : -200.0f;
}

void EditorView::draw ()
{
	const Layout l = computeLayout ();
	fillRect (D2D1::RectF (0, 0, l.width, l.height), Theme::Background);
	if (controller_)
	{
		drawTop (l);
		drawManual (l);
		drawControls (l);
	}
	panel_.draw (*this, controller_ ? controller_->outputGainDb () : 0.0);
}

void EditorView::drawTop (const Layout& l)
{
	wchar_t buf[256];
	const float x0 = 24.0f, x1 = l.panelLeft - 24.0f;
	drawText (Madoi::tr (L"判定したキー", L"Detected key"), x0, 10.0f, x1, 28.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	          Theme::LabelDim);
	// 大きなキー表示
	if (status_ == kStatusManual && appliedState_ == 2)
		swprintf (buf, 256, L"%ls %ls", kNoteNames[appliedTonic_], modeName (appliedMode_));
	else if (hasResult_)
		swprintf (buf, 256, L"%ls %ls", kNoteNames[tonic_], modeName (mode_));
	else
		swprintf (buf, 256, L"%ls", status_ == kStatusAnalyzing ? Madoi::tr (L"分析中…", L"Analyzing…") : L"─");
	drawText (buf, x0, 28.0f, x1, 84.0f, bigFormat_ ? bigFormat_.Get () : readoutFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	          status_ == kStatusManual ? kManualColor : Theme::Label);

	// 確信度(分析中は進み具合)
	const float mx0 = x0, mx1 = std::min (x0 + 420.0f, x1), my = 96.0f;
	const D2D1_RECT_F bar = D2D1::RectF (mx0, my, mx1, my + 14.0f);
	fillRect (bar, Theme::PlotBottom);
	const double thr = controller_->plain (kParamThreshold) / 100.0;
	if (status_ == kStatusAnalyzing)
	{
		fillRect (D2D1::RectF (mx0, my, mx0 + static_cast<float> (progress_) * (mx1 - mx0), my + 14.0f), Theme::Accent);
		swprintf (buf, 256, Madoi::tr (L"分析中 %.1f / %.0f 秒(音のある時間で数える)", L"Analyzing %.1f / %.0f s (counting only while sound is present)"),
		          progress_ * controller_->plain (kParamAnalysisTime), controller_->plain (kParamAnalysisTime));
	}
	else if (hasResult_)
	{
		fillRect (D2D1::RectF (mx0, my, mx0 + static_cast<float> (conf_) * (mx1 - mx0), my + 14.0f), conf_ >= thr ? kGood : kWarn);
		swprintf (buf, 256, Madoi::tr (L"確信度 %.0f %%(しきい値 %.0f %%)", L"Confidence %.0f %% (threshold %.0f %%)"), conf_ * 100.0,
		          thr * 100.0);
	}
	else
		swprintf (buf, 256, L"%ls", Madoi::tr (L"確信度 ─", L"Confidence ─"));
	const float tx = mx0 + static_cast<float> (thr) * (mx1 - mx0);
	line (tx, my - 3.0f, tx, my + 17.0f, Theme::Label, 2.0f);
	drawText (buf, mx1 + 12.0f, my - 2.0f, x1, my + 16.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::Label);

	// 状態
	const wchar_t* line1 = L"";
	const wchar_t* line2 = L"";
	D2D1_COLOR_F col = Theme::Label;
	switch (status_)
	{
		case kStatusWaiting:
			line1 = Madoi::tr (L"未判定: 曲を待っています(伴奏の音が来たら分析を始めます)", L"Not detected: waiting for a song (analysis starts when the accompaniment plays)");
			line2 = Madoi::tr (L"3 秒以上の無音のあとに音が来ると、次の曲として判定し直します", L"After 3 s or more of silence, the next sound starts a new analysis");
			break;
		case kStatusAnalyzing:
			line1 = Madoi::tr (L"未判定(分析中)。決まるまで、受け手(Tune / Harmony)には前のキーか「未判定」を渡しています",
			                   L"Not detected (analyzing). Until decided, receivers (Tune / Harmony) get the previous key or \"not detected\"");
			line2 = Madoi::tr (L"イントロが短い曲でも、決まるまで保留します。歌い出しに間に合わなくても、決まった時点で渡します",
			                   L"Even with a short intro, the key is held until decided and sent as soon as it is ready");
			col = Theme::LabelDim;
			break;
		case kStatusApplied:
			line1 = Madoi::tr (L"自動で適用中", L"Applied automatically");
			col = kGood;
			break;
		case kStatusLowConf:
			line1 = Madoi::tr (L"判定不可: まだ確信度がしきい値未満のため、自動では適用していません(受け手には「判定不可」と出ます)",
			                   L"Cannot decide: confidence is below the threshold, so nothing is applied (receivers show \"cannot decide\")");
			line2 = Madoi::tr (L"30 秒まで聴き続け、しきい値を超えたら自動で適用します。待たずに「このキーで確定」か、下の 12 音から選んでも構いません",
			                   L"Keeps listening up to 30 s and applies the key once confident. Or press \"Confirm this key\" or pick a key below");
			col = kWarn;
			break;
		case kStatusShowOnly:
			line1 = Madoi::tr (L"Manual: 判定を表示しているだけです。「このキーで確定」で渡します", L"Manual: shown only. Press \"Confirm this key\" to send it");
			col = kWarn;
			break;
		case kStatusManual:
			line1 = Madoi::tr (L"手動で確定したキーを渡しています(自動判定では上書きしません)", L"Sending the manually confirmed key (auto detection does not override it)");
			col = kManualColor;
			break;
		case kStatusOtherOwner:
			line1 = Madoi::tr (L"ほかの AutoAdapt が動作中のため、受け手には渡していません",
			                   L"Another AutoAdapt is running, so this one sends nothing to receivers");
			line2 = Madoi::tr (L"AutoAdapt は 1 つにしてください。先に動いている方を止めるか外すと、こちらが引き継ぎます",
			                   L"Use only one AutoAdapt. Stop or remove the other one and this one takes over");
			col = kWarn;
			break;
		case kStatusBypass:
			line1 = Madoi::tr (L"Bypass 中: 何も渡していません(受け手は「未判定」)", L"Bypassed: nothing is sent (receivers see \"not detected\")");
			col = kWarn;
			break;
		default: break;
	}
	if (!known_)
		line1 = Madoi::tr (L"処理が止まっています", L"Processing is stopped");
	drawText (line1, x0, 124.0f, x1, 144.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, col);
	drawText (line2, x0, 144.0f, x1, 164.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	// 今渡しているキー
	if (appliedState_ > 0)
		swprintf (buf, 256, Madoi::tr (L"受け手に渡しているキー: %ls %ls(%ls)", L"Key sent to receivers: %ls %ls (%ls)"), kNoteNames[appliedTonic_],
		          modeName (appliedMode_), appliedState_ == 2 ? Madoi::tr (L"手動確定", L"manual") : Madoi::tr (L"自動", L"auto"));
	else
		swprintf (buf, 256, L"%ls", status_ == kStatusLowConf ? Madoi::tr (L"受け手に渡しているキー: なし(判定不可)", L"Key sent to receivers: none (cannot decide)")
		                                                      : Madoi::tr (L"受け手に渡しているキー: なし(未判定)", L"Key sent to receivers: none (not detected)"));
	drawText (buf, x0, 172.0f, x1, 192.0f, readoutFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, appliedState_ ? Theme::Label : Theme::LabelDim);
	swprintf (buf, 256, Madoi::tr (L"入力 %.0f dBFS", L"Input %.0f dBFS"), std::max (-99.0f, levelDb_));
	drawText (buf, x0, 194.0f, x1, 212.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
}

void EditorView::drawManual (const Layout&)
{
	drawButton (*this, reanalyzeButton (), Madoi::tr (L"再判定", L"Re-analyze"), false);
	drawButton (*this, confirmButton (), Madoi::tr (L"このキーで確定", L"Confirm this key"), false);
	drawButton (*this, clearButton (), Madoi::tr (L"手動確定を外す", L"Clear manual"), false);
	drawText (Madoi::tr (L"手動で選ぶ(押すとそのキーで確定)", L"Pick manually (click to confirm)"), 24.0f, 266.0f, 600.0f, 284.0f,
	          labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	const int pm = pickMode_ >= 0 ? pickMode_ : (appliedState_ ? appliedMode_ : (hasResult_ ? mode_ : 0));
	for (int k = 0; k < 12; ++k)
		drawButton (*this, keyButton (k), kNoteNames[k], appliedState_ == 2 && appliedTonic_ == k);
	for (int m = 0; m < 2; ++m)
		drawButton (*this, modeButton (m), modeName (m), pm == m);
}

void EditorView::drawControls (const Layout& l)
{
	fillRect (D2D1::RectF (0.0f, l.ctrlTop, l.panelLeft, l.height), Theme::PanelBackground);
	line (0.0f, l.ctrlTop, l.panelLeft, l.ctrlTop, Theme::GridMajor);
	const bool manual = controller_->plain (kParamMode) >= 0.5;
	drawText (L"Mode", 24.0f, l.ctrlTop + 24.0f, 200.0f, l.ctrlTop + 42.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	drawButton (*this, autoManualButton (l, 0), L"Auto", !manual);
	drawButton (*this, autoManualButton (l, 1), L"Manual", manual);
	const float kx = 260.0f;
	for (int i = 0; i < kKnobs; ++i)
	{
		knobs_[i].setCenter (kx + i * kKnobSpacing, l.ctrlTop + 58.0f);
		knobs_[i].draw (*this, controller_, Theme::Accent);
	}
	drawText (Madoi::tr (L"AutoAdapt は伴奏(BGM)のソースに 1 つだけ入れてください。キーは声のソースの Tune / Harmony が受け取ります",
	                     L"Put exactly one AutoAdapt on the accompaniment (BGM) source. Tune / Harmony on the voice source receive the key"),
	          kx + kKnobs * kKnobSpacing, l.ctrlTop + 30.0f, l.panelLeft - 16.0f, l.ctrlTop + 90.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
}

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
}

bool EditorView::onWheelNotches (float notches, bool, bool shift)
{
	if (panel_.wheel (mouseX_, mouseY_, notches, shift, controller_))
		return true;
	if (ParamKnob* k = knobAt (mouseX_, mouseY_))
		return k->wheel (mouseX_, mouseY_, notches, shift, controller_);
	return false;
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
			else if (ParamKnob* k = draggingKnob ())
				k->mouseMove (mouseY_, shift, controller_);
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
			if (!controller_)
				return 0;
			const Layout l = computeLayout ();
			if (panel_.mouseDown (mouseX_, mouseY_, controller_))
			{
				if (panel_.knobDragging ())
					SetCapture (hwnd_);
				return 0;
			}
			if (inRect (reanalyzeButton (), mouseX_, mouseY_))
			{
				controller_->reanalyze ();
				return 0;
			}
			if (inRect (confirmButton (), mouseX_, mouseY_))
			{
				if (hasResult_)
					controller_->confirmKey (tonic_, mode_);
				return 0;
			}
			if (inRect (clearButton (), mouseX_, mouseY_))
			{
				controller_->clearManual ();
				return 0;
			}
			const int pm = pickMode_ >= 0 ? pickMode_ : (appliedState_ ? appliedMode_ : (hasResult_ ? mode_ : 0));
			for (int k = 0; k < 12; ++k)
				if (inRect (keyButton (k), mouseX_, mouseY_))
				{
					controller_->confirmKey (k, pm);
					return 0;
				}
			for (int m = 0; m < 2; ++m)
				if (inRect (modeButton (m), mouseX_, mouseY_))
				{
					pickMode_ = m;
					// 手動確定中なら、そのままモードだけ変える
					if (appliedState_ == 2)
						controller_->confirmKey (appliedTonic_, m);
					return 0;
				}
			for (int m = 0; m < 2; ++m)
				if (inRect (autoManualButton (l, m), mouseX_, mouseY_))
				{
					controller_->setPlain (kParamMode, m);
					return 0;
				}
			if (ParamKnob* k = knobAt (mouseX_, mouseY_))
			{
				if (k->mouseDown (mouseX_, mouseY_, controller_))
					SetCapture (hwnd_);
			}
			return 0;
		}
		case WM_LBUTTONUP:
		{
			bool handled = panel_.mouseUp (controller_);
			if (ParamKnob* k = draggingKnob ())
				handled = k->mouseUp (controller_);
			if (handled && GetCapture () == hwnd_)
				ReleaseCapture ();
			return 0;
		}
		case WM_CAPTURECHANGED:
			cancelDrags ();
			return 0;
		case WM_LBUTTONDBLCLK:
		{
			if (!controller_)
				return 0;
			if (panel_.doubleClick (mouseX_, mouseY_, controller_))
				return 0;
			if (ParamKnob* k = knobAt (mouseX_, mouseY_))
				k->doubleClick (mouseX_, mouseY_, controller_);
			return 0;
		}
		case WM_SETCURSOR:
			if (LOWORD (lp) == HTCLIENT)
			{
				const Layout l = computeLayout ();
				LPCWSTR id = IDC_ARROW;
				if (panel_.knobDragging () || panel_.hitKnob (mouseX_, mouseY_) || draggingKnob () || knobAt (mouseX_, mouseY_))
					id = IDC_SIZENS;
				else
				{
					bool hand = inRect (reanalyzeButton (), mouseX_, mouseY_) || inRect (confirmButton (), mouseX_, mouseY_) ||
					            inRect (clearButton (), mouseX_, mouseY_);
					for (int k = 0; k < 12; ++k)
						hand = hand || inRect (keyButton (k), mouseX_, mouseY_);
					for (int m = 0; m < 2; ++m)
						hand = hand || inRect (modeButton (m), mouseX_, mouseY_) || inRect (autoManualButton (l, m), mouseX_, mouseY_);
					if (hand)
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

} // namespace AutoAdapt
