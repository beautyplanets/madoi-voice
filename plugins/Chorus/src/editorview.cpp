// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "editorview.h"
#include "lang.h"

#include "theme.h"
#include "util.h"

#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Madoi;

namespace Chorus {

namespace {
constexpr float kKnobSpacing = 76.0f;
const D2D1_COLOR_F kLeft = {0.38f, 0.94f, 0.92f, 1.0f};
const D2D1_COLOR_F kRight = {1.00f, 0.42f, 0.72f, 1.0f};
const D2D1_COLOR_F kDim = {0.45f, 0.48f, 0.55f, 1.0f};

enum MenuId : UINT
{
	kMenuBuiltin = 1000,
	kMenuUser = 2000,
	kMenuSave = 3000,
	kMenuLoad,
	kMenuOpenFolder,
};

struct KnobDef
{
	ParamID id;
	const wchar_t* label;
	double origin;
};
const KnobDef kKnobDefs[] = {
    {kParamRate, Madoi::tr (L"速さ", L"Rate"), 0.0},          {kParamDepth, Madoi::tr (L"深さ", L"Depth"), 0.0},
    {kParamDelay, Madoi::tr (L"遅れ", L"Delay"), 0.0},        {kParamFeedback, Madoi::tr (L"繰り返し", L"Feedback"), 0.5},
    {kParamVoices, Madoi::tr (L"声の数", L"Voices"), 0.0},    {kParamWidth, Madoi::tr (L"広がり", L"Width"), 0.0},
    {kParamMix, Madoi::tr (L"割合", L"Mix"), 0.0},            {kParamLowCut, Madoi::tr (L"低域カット", L"Low cut"), 0.0},
    {kParamHighCut, Madoi::tr (L"高域カット", L"High cut"), 1.0},
};
constexpr double kSpanSec = 4.0; // 遅れの動きを出す長さ

} // namespace

EditorView::EditorView (Controller* controller)
: D2DView (kDefaultWidth, kDefaultHeight, kMinWidth, kMinHeight), controller_ (controller)
{
	if (controller_)
		controller_->addRef ();
	for (int i = 0; i < kKnobs; ++i)
		knobs_[i].setup (kKnobDefs[i].id, kKnobDefs[i].label, kKnobDefs[i].origin);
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
	l.ctrlTop = l.height - 112.0f;
	l.left = 56.0f;
	l.right = std::max (l.left + 40.0f, l.panelLeft - 32.0f);
	l.top = 54.0f;
	l.bottom = std::max (l.top + 40.0f, l.ctrlTop - 24.0f);
	panel_.setBounds (l.panelLeft, l.width, 32.0f, l.height - 28.0f, l.height);
	return l;
}

D2D1_RECT_F EditorView::modeButton (const Layout& l, int i) const
{
	const float x = l.left + kKnobs * kKnobSpacing - 16.0f;
	const float y = l.ctrlTop + 28.0f + i * 30.0f;
	return D2D1::RectF (x, y, x + 120.0f, y + 26.0f);
}

//------------------------------------------------------------------------------
// 毎フレームの更新
//------------------------------------------------------------------------------
void EditorView::onFrame (double dt)
{
	computeLayout ();
	SharedState* s = controller_ ? controller_->shared () : nullptr;
	panel_.update (dt, s, controller_ && controller_->clipAutoClear ());
	bool got = false;
	if (s)
	{
		const float ph = s->extra[kExtraPhase].take ();
		const float w = s->extra[kExtraWet].take ();
		wetDb_ = w > 0.0f ? w - kOffset : -200.0f;
		if (ph > 0.0f)
		{
			phase_ = (ph - 1.0f) / 1000.0f;
			got = true;
		}
	}
	if (!got && controller_) // 音が来ていない間も、速さに合わせて動かしておく
	{
		phase_ += controller_->plain (kParamRate) * dt;
		phase_ -= std::floor (phase_);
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
		wchar_t buf[200];
		swprintf (buf, 200, Madoi::tr (L"プリセット: %ls  ▼", L"Preset: %ls  ▼"), controller_->presetDisplayName ().c_str ());
		drawButton (*this, presetRect (), buf, false);
		drawMap (l);
		drawControls (l);
	}
	panel_.draw (*this, controller_ ? controller_->outputGainDb () : 0.0);
}

void EditorView::drawMap (const Layout& l)
{
	const D2D1_RECT_F r = mapRect (l);
	fillRect (r, Theme::PlotBottom);
	const int mode = controller_->getParamNormalized (kParamMode) >= 0.5 ? kModeFlanger : kModeChorus;
	const double rate = controller_->plain (kParamRate);
	const double depth = controller_->plain (kParamDepth) * 0.01;
	const double delayMs = controller_->plain (kParamDelay);
	const int voices = mode == kModeFlanger ? 1 : roundIndex (controller_->plain (kParamVoices) - 1.0, 3) + 1;
	const double rightOffset = controller_->plain (kParamWidth) * 0.01 * 0.5;
	const bool bypass = controller_->getParamNormalized (kParamBypass) >= 0.5;
	// 縦の範囲: 0〜(遅れの最大 × 1.1)
	const double top = std::max (1.0, (mode == kModeFlanger ? delayMs : delayMs * (1.0 + 0.45)) * 1.1);
	auto dy = [&] (double ms) { return r.bottom - static_cast<float> (std::clamp (ms / top, 0.0, 1.0)) * (r.bottom - r.top); };
	auto tx = [&] (double ago) { return r.right - static_cast<float> (ago / kSpanSec) * (r.right - r.left); };

	wchar_t buf[160];
	const double step = top > 20.0 ? 10.0 : (top > 8.0 ? 5.0 : (top > 3.0 ? 1.0 : 0.5));
	for (double ms = 0.0; ms <= top + 1e-9; ms += step)
	{
		const float y = dy (ms);
		line (r.left, y, r.right, y, ms == 0.0 ? Theme::GridMajor : Theme::GridMinor);
		swprintf (buf, 160, step < 1.0 ? L"%.1f ms" : L"%.0f ms", ms);
		drawText (buf, r.left - 54.0f, y - 8.0f, r.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::LabelDim);
	}
	for (int s = 0; s <= static_cast<int> (kSpanSec); ++s)
	{
		const float x = tx (s);
		line (x, r.top, x, r.bottom, Theme::GridMinor);
		swprintf (buf, 160, s == 0 ? Madoi::tr (L"今", L"Now") : Madoi::tr (L"%d 秒前", L"-%d s"), s);
		drawText (buf, x - 30.0f, r.bottom + 2.0f, x + 30.0f, r.bottom + 18.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	}
	swprintf (buf, 160, Madoi::tr (L"遅れの動き(水色 = 左、桃色 = 右。線 1 本が声 1 つ)  %.2f Hz", L"Delay movement (cyan = left, pink = right; one line per voice)  %.2f Hz"), rate);
	drawText (buf, r.left, r.top - 18.0f, r.right, r.top - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	          Theme::LabelDim);

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	const int px = std::max (2, static_cast<int> (r.right - r.left) / 2);
	for (int c = 1; c >= 0; --c)
		for (int v = 0; v < voices; ++v)
		{
			std::vector<D2D1_POINT_2F> pts;
			for (int k = 0; k <= px; ++k)
			{
				const double ago = kSpanSec * k / px;
				const double ph = phase_ - rate * ago + static_cast<double> (v) / voices + (c == 1 ? rightOffset : 0.0);
				pts.push_back (D2D1::Point2F (tx (ago), dy (delayAt (mode, delayMs, depth, ph))));
			}
			D2D1_COLOR_F col = c == 0 ? kLeft : kRight;
			col.a = bypass ? 0.3f : (v == 0 ? 1.0f : 0.6f);
			strokePolyline (pts, col, v == 0 ? 2.0f : 1.4f);
		}
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);

	if (wetDb_ > -120.0f)
	{
		swprintf (buf, 160, Madoi::tr (L"揺らした音の出力 %.1f dB", L"Modulated output %.1f dB"), wetDb_);
		drawText (buf, r.right - 360.0f, r.top + 4.0f, r.right - 8.0f, r.top + 20.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::Label);
	}
}

void EditorView::drawControls (const Layout& l)
{
	fillRect (D2D1::RectF (0.0f, l.ctrlTop, l.panelLeft, l.height), Theme::PanelBackground);
	line (0.0f, l.ctrlTop, l.panelLeft, l.ctrlTop, Theme::GridMajor);
	const float cy = l.ctrlTop + 58.0f;
	const bool flanger = controller_->getParamNormalized (kParamMode) >= 0.5;
	for (int i = 0; i < kKnobs; ++i)
	{
		knobs_[i].setCenter (l.left - 10.0f + i * kKnobSpacing, cy);
		// フランジャーでは声の数を使わない
		const bool unused = flanger && kKnobDefs[i].id == kParamVoices;
		knobs_[i].draw (*this, controller_, unused ? kDim : Theme::Accent);
	}
	const struct
	{
		int knob;
		bool off;
	} offs[] = {{7, controller_->plain (kParamLowCut) <= kLowCutOff}, {8, controller_->plain (kParamHighCut) >= kHighCutOff}};
	for (const auto& o : offs)
		if (o.off)
		{
			const D2D1_POINT_2F c = knobs_[o.knob].center ();
			const float y = c.y + ParamKnob::kRadius + 7.0f;
			fillRect (D2D1::RectF (c.x - 36.0f, y, c.x + 36.0f, y + 18.0f), Theme::PanelBackground);
			drawText (Madoi::tr (L"オフ", L"Off"), c.x - 36.0f, y, c.x + 36.0f, y + 18.0f, labelFormat (),
			          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::Label);
		}
	const D2D1_RECT_F b0 = modeButton (l, 0);
	drawText (Madoi::tr (L"モード", L"Mode"), b0.left, l.ctrlTop + 8.0f, b0.left + 200.0f, l.ctrlTop + 24.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	drawButton (*this, modeButton (l, 0), Madoi::tr (L"コーラス", L"Chorus"), !flanger);
	drawButton (*this, modeButton (l, 1), Madoi::tr (L"フランジャー", L"Flanger"), flanger);
}

//------------------------------------------------------------------------------
// プリセット
//------------------------------------------------------------------------------
void EditorView::showPresetMenu ()
{
	if (!controller_)
		return;
	HMENU menu = CreatePopupMenu ();
	const auto& builtins = builtinPresets ();
	for (size_t i = 0; i < builtins.size (); ++i)
		AppendMenuW (menu, MF_STRING, kMenuBuiltin + i, builtins[i].name.c_str ());
	const std::vector<std::wstring> users = listUserPresets ();
	if (!users.empty ())
	{
		AppendMenuW (menu, MF_SEPARATOR, 0, nullptr);
		for (size_t i = 0; i < users.size () && i < 900; ++i)
		{
			std::wstring name = users[i].substr (users[i].find_last_of (L'\\') + 1);
			name = name.substr (0, name.find_last_of (L'.'));
			AppendMenuW (menu, MF_STRING, kMenuUser + i, name.c_str ());
		}
	}
	AppendMenuW (menu, MF_SEPARATOR, 0, nullptr);
	AppendMenuW (menu, MF_STRING, kMenuSave, Madoi::tr (L"今の設定を保存...", L"Save current settings..."));
	AppendMenuW (menu, MF_STRING, kMenuLoad, Madoi::tr (L"ファイルから読み込む...", L"Load from file..."));
	AppendMenuW (menu, MF_STRING, kMenuOpenFolder, Madoi::tr (L"プリセットのフォルダを開く", L"Open preset folder"));

	const D2D1_RECT_F r = presetRect ();
	const float s = dpiScale ();
	POINT pt {static_cast<LONG> (r.left * s), static_cast<LONG> (r.bottom * s)};
	ClientToScreen (hwnd_, &pt);
	const UINT cmd = TrackPopupMenu (menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, hwnd_, nullptr);
	DestroyMenu (menu);

	if (cmd >= kMenuBuiltin && cmd < kMenuBuiltin + builtins.size ())
		controller_->applyPreset (builtins[cmd - kMenuBuiltin]);
	else if (cmd >= kMenuUser && cmd < kMenuUser + users.size ())
	{
		Preset p;
		if (loadPresetFile (users[cmd - kMenuUser], p))
			controller_->applyPreset (p);
	}
	else if (cmd == kMenuSave || cmd == kMenuLoad)
	{
		const std::wstring dir = userPresetDir (true);
		wchar_t file[MAX_PATH] = L"";
		if (cmd == kMenuSave)
		{
			std::wstring name = controller_->presetName ();
			for (auto& c : name)
				if (wcschr (L"\\/:*?\"<>|", c)) c = L'_';
			wcsncpy_s (file, name.c_str (), _TRUNCATE);
		}
		OPENFILENAMEW ofn {};
		ofn.lStructSize = sizeof (ofn);
		ofn.hwndOwner = hwnd_;
		ofn.lpstrFilter = Madoi::tr (L"MadoiChorus プリセット (*.mcho)\0*.mcho\0", L"MadoiChorus preset (*.mcho)\0*.mcho\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mcho";
		if (cmd == kMenuSave)
		{
			ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
			if (GetSaveFileNameW (&ofn))
			{
				std::wstring path = file;
				std::wstring name = path.substr (path.find_last_of (L'\\') + 1);
				name = name.substr (0, name.find_last_of (L'.'));
				if (savePresetFile (path, controller_->currentAsPreset (name)))
					controller_->applyPreset (controller_->currentAsPreset (name)); // 名前の表示を更新
				else
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiChorus", MB_OK | MB_ICONWARNING);
			}
		}
		else
		{
			ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
			Preset p;
			if (GetOpenFileNameW (&ofn))
			{
				if (loadPresetFile (file, p))
					controller_->applyPreset (p);
				else
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiChorus", MB_OK | MB_ICONWARNING);
			}
		}
	}
	else if (cmd == kMenuOpenFolder)
	{
		const std::wstring dir = userPresetDir (true);
		ShellExecuteW (hwnd_, L"open", dir.c_str (), nullptr, nullptr, SW_SHOWNORMAL);
	}
	invalidate ();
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
			const Layout l = computeLayout ();
			if (!controller_)
				return 0;
			if (panel_.mouseDown (mouseX_, mouseY_, controller_))
			{
				if (panel_.knobDragging ())
					SetCapture (hwnd_);
				return 0;
			}
			if (inRect (presetRect (), mouseX_, mouseY_))
			{
				showPresetMenu ();
				return 0;
			}
			for (int i = 0; i < 2; ++i)
				if (inRect (modeButton (l, i), mouseX_, mouseY_))
				{
					editParam (controller_, kParamMode, i);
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
				if (panel_.knobDragging () || panel_.hitKnob (mouseX_, mouseY_) || draggingKnob () ||
				    knobAt (mouseX_, mouseY_))
					id = IDC_SIZENS;
				else if (inRect (presetRect (), mouseX_, mouseY_))
					id = IDC_HAND;
				for (int i = 0; i < 2; ++i)
					if (inRect (modeButton (l, i), mouseX_, mouseY_))
						id = IDC_HAND;
				SetCursor (LoadCursorW (nullptr, id));
				return TRUE;
			}
			break;
		default: break;
	}
	return D2DView::handleMessage (msg, wp, lp);
}

} // namespace Chorus
