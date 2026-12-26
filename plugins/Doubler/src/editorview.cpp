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

namespace Doubler {

namespace {
constexpr float kKnobSpacing = 80.0f;
constexpr double kMapMaxMs = 70.0; // 配置図の縦の範囲(0〜70ms)
const D2D1_COLOR_F kDry = {0.80f, 0.84f, 0.93f, 1.0f};
const D2D1_COLOR_F kVoiceColor[kMaxVoices] = {
    {0.38f, 0.94f, 0.92f, 1.0f}, {1.00f, 0.42f, 0.72f, 1.0f}, {0.98f, 0.74f, 0.26f, 1.0f}, {0.62f, 0.58f, 0.98f, 1.0f}};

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
    {kParamDelay, Madoi::tr (L"遅れ", L"Delay"), 0.0},     {kParamSpread, Madoi::tr (L"声ごとの差", L"Spread"), 0.0}, {kParamPitch, Madoi::tr (L"音程の揺れ", L"Pitch drift"), 0.0},
    {kParamRate, Madoi::tr (L"揺れの速さ", L"Drift rate"), 0.0}, {kParamWidth, Madoi::tr (L"広がり", L"Width"), 0.0},     {kParamLevel, Madoi::tr (L"重ねる大きさ", L"Level"), 1.0},
    {kParamLowCut, Madoi::tr (L"低域カット", L"Low cut"), 0.0}, {kParamHighCut, Madoi::tr (L"高域カット", L"High cut"), 1.0},
};

// DSP と同じ並べ方(-1〜1)
double layoutPos (int voices, int v)
{
	static const double layout[kMaxVoices][kMaxVoices] = {
	    {0.0, 0.0, 0.0, 0.0}, {-1.0, 1.0, 0.0, 0.0}, {-1.0, 0.0, 1.0, 0.0}, {-1.0, -1.0 / 3.0, 1.0 / 3.0, 1.0}};
	return layout[std::clamp (voices, 1, kMaxVoices) - 1][v];
}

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

D2D1_RECT_F EditorView::voiceButton (const Layout& l, int i) const
{
	const float x = l.left + 4.0f + kKnobs * kKnobSpacing - 10.0f + (i % 2) * 40.0f;
	const float y = l.ctrlTop + 28.0f + (i / 2) * 30.0f;
	return D2D1::RectF (x, y, x + 36.0f, y + 24.0f);
}

float EditorView::panToX (const Layout& l, double pan) const
{
	return l.left + static_cast<float> ((std::clamp (pan, -1.0, 1.0) + 1.0) * 0.5) * (l.right - l.left);
}

float EditorView::msToY (const Layout& l, double ms) const
{
	return l.top + static_cast<float> (std::clamp (ms / kMapMaxMs, 0.0, 1.0)) * (l.bottom - l.top);
}

//------------------------------------------------------------------------------
// 毎フレームの更新
//------------------------------------------------------------------------------
void EditorView::onFrame (double dt)
{
	computeLayout ();
	SharedState* s = controller_ ? controller_->shared () : nullptr;
	panel_.update (dt, s, controller_ && controller_->clipAutoClear ());
	live_ = false;
	if (s)
		for (int v = 0; v < kMaxVoices; ++v)
		{
			const float c = s->extra[kExtraCents + v].take ();
			const float d = s->extra[kExtraDelay + v].take ();
			if (d > 0.0f)
			{
				live_ = true;
				delay_[v] = d;
				// 数字が読めるように、表示はゆっくり変える
				cents_[v] += (c - cents_[v]) * static_cast<float> (std::min (1.0, dt * 4.0));
			}
		}
	if (!live_ && controller_)
	{
		// 音が流れていないときは、設定から計算した位置
		const int n = voicesOf (controller_->plain (kParamVoices));
		for (int v = 0; v < n; ++v)
			delay_[v] = static_cast<float> (controller_->plain (kParamDelay) +
			                                controller_->plain (kParamSpread) * (v - 0.5 * (n - 1)));
	}
	trailAcc_ += std::min (dt, 0.5);
	while (trailAcc_ >= 1.0 / 30.0)
	{
		trailAcc_ -= 1.0 / 30.0;
		for (int v = 0; v < kMaxVoices; ++v)
			trail_[v][trailPos_] = delay_[v];
		trailPos_ = (trailPos_ + 1) % kTrail;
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
	wchar_t buf[96];
	for (int ms = 0; ms <= kMapMaxMs; ms += 10)
	{
		const float y = msToY (l, ms);
		line (r.left, y, r.right, y, ms == 0 ? Theme::GridMajor : Theme::GridMinor);
		swprintf (buf, 96, L"%d ms", ms);
		drawText (buf, r.left - 54.0f, y - 8.0f, r.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::LabelDim);
	}
	for (double p : {-1.0, -0.5, 0.0, 0.5, 1.0})
	{
		const float x = panToX (l, p);
		line (x, r.top, x, r.bottom, p == 0.0 ? Theme::GridMajor : Theme::GridMinor);
	}
	drawText (Madoi::tr (L"左", L"L"), r.left, r.bottom + 2.0f, r.left + 40.0f, r.bottom + 18.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	drawText (Madoi::tr (L"中央", L"C"), (r.left + r.right) * 0.5f - 30.0f, r.bottom + 2.0f, (r.left + r.right) * 0.5f + 30.0f,
	          r.bottom + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	drawText (Madoi::tr (L"右", L"R"), r.right - 40.0f, r.bottom + 2.0f, r.right, r.bottom + 18.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::LabelDim);
	drawText (Madoi::tr (L"声の配置(横 = 左右、縦 = 遅れ。線は直近 3 秒の遅れの動き、数字は音程のずれ)", L"Voice layout (x = pan, y = delay; lines = last 3 s of delay movement, numbers = pitch offset)"), r.left, r.top - 18.0f,
	          r.right, r.top - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	// 元の声
	const float cx = panToX (l, 0.0), cy = msToY (l, 0.0);
	fillRect (D2D1::RectF (cx - 6.0f, cy, cx + 6.0f, cy + 8.0f), kDry);
	drawText (Madoi::tr (L"元の声", L"Original"), cx + 10.0f, cy, cx + 90.0f, cy + 16.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, kDry);

	const int n = voicesOf (controller_->plain (kParamVoices));
	const double width = controller_->plain (kParamWidth) * 0.01;
	const bool bypass = controller_->getParamNormalized (kParamBypass) >= 0.5;
	for (int v = 0; v < n; ++v)
	{
		const float x = panToX (l, layoutPos (n, v) * width);
		D2D1_COLOR_F col = kVoiceColor[v];
		if (bypass)
			col.a = 0.35f;
		// 軌跡(上から下へ時間が流れる)
		std::vector<D2D1_POINT_2F> pts;
		pts.reserve (kTrail);
		const float spanX = 26.0f;
		for (int i = 0; i < kTrail; ++i)
		{
			const int k = (trailPos_ + i) % kTrail;
			pts.push_back (D2D1::Point2F (x - spanX + spanX * i / (kTrail - 1), msToY (l, trail_[v][k])));
		}
		D2D1_COLOR_F tc = col;
		tc.a *= 0.5f;
		strokePolyline (pts, tc, 1.5f);
		const float y = msToY (l, delay_[v]);
		brush ()->SetColor (col);
		rt ()->FillEllipse (D2D1::Ellipse (D2D1::Point2F (x, y), 7.0f, 7.0f), brush ());
		if (live_)
			swprintf (buf, 96, Madoi::tr (L"声%d  %.1f ms  ±%.1f¢", L"Voice %d  %.1f ms  ±%.1f¢"), v + 1, delay_[v], cents_[v]);
		else
			swprintf (buf, 96, Madoi::tr (L"声%d  %.1f ms", L"Voice %d  %.1f ms"), v + 1, delay_[v]);
		const bool rightSide = x > (r.left + r.right) * 0.5f + 1.0f;
		if (rightSide)
			drawText (buf, x - 200.0f, y - 8.0f, x - 12.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING, col);
		else
			drawText (buf, x + 12.0f, y - 8.0f, x + 200.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, col);
	}
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);
}

void EditorView::drawControls (const Layout& l)
{
	fillRect (D2D1::RectF (0.0f, l.ctrlTop, l.panelLeft, l.height), Theme::PanelBackground);
	line (0.0f, l.ctrlTop, l.panelLeft, l.ctrlTop, Theme::GridMajor);
	const float cy = l.ctrlTop + 58.0f;
	for (int i = 0; i < kKnobs; ++i)
	{
		knobs_[i].setCenter (l.left - 10.0f + i * kKnobSpacing, cy);
		knobs_[i].draw (*this, controller_, Theme::Accent);
	}
	// フィルタの端は「オフ」
	const bool off[2] = {controller_->plain (kParamLowCut) <= kLowCutOff, controller_->plain (kParamHighCut) >= kHighCutOff};
	for (int k = 0; k < 2; ++k)
		if (off[k])
		{
			const D2D1_POINT_2F c = knobs_[6 + k].center ();
			const float y = c.y + ParamKnob::kRadius + 7.0f;
			fillRect (D2D1::RectF (c.x - 38.0f, y, c.x + 38.0f, y + 18.0f), Theme::PanelBackground);
			drawText (Madoi::tr (L"オフ", L"Off"), c.x - 38.0f, y, c.x + 38.0f, y + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
			          Theme::Label);
		}
	const int n = voicesOf (controller_->plain (kParamVoices));
	const D2D1_RECT_F b0 = voiceButton (l, 0);
	drawText (Madoi::tr (L"声の数", L"Voices"), b0.left, l.ctrlTop + 8.0f, b0.left + 80.0f, l.ctrlTop + 24.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	const wchar_t* labels[kMaxVoices] = {L"1", L"2", L"3", L"4"};
	for (int i = 0; i < kMaxVoices; ++i)
		drawButton (*this, voiceButton (l, i), labels[i], n == i + 1);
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiDoubler プリセット (*.mdbl)\0*.mdbl\0", L"MadoiDoubler preset (*.mdbl)\0*.mdbl\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mdbl";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiDoubler", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiDoubler", MB_OK | MB_ICONWARNING);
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
			for (int i = 0; i < kMaxVoices; ++i)
				if (inRect (voiceButton (l, i), mouseX_, mouseY_))
				{
					controller_->setPlain (kParamVoices, i + 1.0);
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
				for (int i = 0; i < kMaxVoices; ++i)
					if (inRect (voiceButton (l, i), mouseX_, mouseY_))
						id = IDC_HAND;
				SetCursor (LoadCursorW (nullptr, id));
				return TRUE;
			}
			break;
		default: break;
	}
	return D2DView::handleMessage (msg, wp, lp);
}

} // namespace Doubler
