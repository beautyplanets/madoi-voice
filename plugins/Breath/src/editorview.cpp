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

namespace Breath {

namespace {
constexpr float kKnobSpacing = 84.0f;
constexpr double kMapMinDb = -90.0, kMapMaxDb = 0.0;
const D2D1_COLOR_F kVoiceBg = {0.30f, 0.45f, 0.85f, 0.30f};
const D2D1_COLOR_F kCandBg = {1.00f, 0.42f, 0.72f, 0.16f};
const D2D1_COLOR_F kCutBg = {1.00f, 0.42f, 0.72f, 0.55f};
const D2D1_COLOR_F kLevel = {0.92f, 0.94f, 0.98f, 1.0f};
const D2D1_COLOR_F kRef = {0.98f, 0.74f, 0.26f, 1.0f};
const D2D1_COLOR_F kFloorCol = {0.55f, 0.58f, 0.65f, 1.0f};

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
    {kParamReduction, Madoi::tr (L"下げる量", L"Reduction"), 0.0}, {kParamMargin, Madoi::tr (L"声との差", L"Margin"), 0.0},
    {kParamFloor, Madoi::tr (L"下限", L"Floor"), 0.0},         {kParamSens, Madoi::tr (L"判定の甘さ", L"Sensitivity"), 0.0},
};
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

D2D1_RECT_F EditorView::listenButton (const Layout& l) const
{
	const float x = l.left - 10.0f + kKnobs * kKnobSpacing - 24.0f;
	return D2D1::RectF (x, l.ctrlTop + 40.0f, x + 190.0f, l.ctrlTop + 68.0f);
}

//------------------------------------------------------------------------------
// 毎フレームの更新
//------------------------------------------------------------------------------
void EditorView::onFrame (double dt)
{
	computeLayout ();
	SharedState* s = controller_ ? controller_->shared () : nullptr;
	panel_.update (dt, s, controller_ && controller_->clipAutoClear ());
	Point p;
	p.dt = static_cast<float> (std::min (dt, 0.5));
	if (s)
	{
		const float lv = s->extra[kExtraLevel].take ();
		const float st = s->extra[kExtraState].take ();
		const float rf = s->extra[kExtraVoiceRef].take ();
		p.reduceDb = s->extra[kExtraReduce].take ();
		// 区間(10ms)より画面のフレームが短いと、値が来ないことがある。そのときは前の値
		if (lv > 0.0f)
		{
			lastLevel_ = lv - kOffset;
			lastState_ = static_cast<int> (st + 0.5f);
			if (rf > 0.0f)
				lastRef_ = rf - kOffset;
		}
	}
	p.levelDb = lastLevel_;
	p.refDb = lastRef_;
	p.state = lastState_;
	const bool reduced = p.state == 3;
	if (reduced && !prevReduced_)
		++breaths_;
	prevReduced_ = reduced;
	hist_[histPos_] = p;
	histPos_ = (histPos_ + 1) % kHist;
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
	auto dy = [&] (double db) {
		return r.top + static_cast<float> (std::clamp ((kMapMaxDb - db) / (kMapMaxDb - kMapMinDb), 0.0, 1.0)) * (r.bottom - r.top);
	};
	auto tx = [&] (double ago) { return r.right - static_cast<float> (ago / kSpanSec) * (r.right - r.left); };
	wchar_t buf[200];
	for (int db = 0; db >= kMapMinDb; db -= 15)
	{
		const float y = dy (db);
		line (r.left, y, r.right, y, Theme::GridMinor);
		swprintf (buf, 200, L"%d dB", db);
		drawText (buf, r.left - 54.0f, y - 8.0f, r.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::LabelDim);
	}
	for (int s = 0; s <= kSpanSec; s += 2)
	{
		const float x = tx (s);
		line (x, r.top, x, r.bottom, Theme::GridMinor);
		swprintf (buf, 200, s == 0 ? Madoi::tr (L"今", L"Now") : Madoi::tr (L"%d 秒前", L"-%d s"), s);
		drawText (buf, x - 30.0f, r.bottom + 2.0f, x + 30.0f, r.bottom + 18.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	}
	drawText (Madoi::tr (L"白 = レベル、青 = 声、薄い桃色 = 息の候補、桃色 = 下げた所、黄色 = これより小さいと息の候補、灰色 = 下限", L"white = level, blue = voice, light pink = breath candidate, pink = reduced, yellow = breath below this, gray = floor"),
	          r.left, r.top - 18.0f, r.right, r.top - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	const double margin = controller_->plain (kParamMargin);
	const double floor = controller_->plain (kParamFloor);
	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	// 背景(判定)
	double ago = 0.0;
	std::vector<D2D1_POINT_2F> level, ref;
	for (int i = 1; i <= kHist && ago <= kSpanSec; ++i)
	{
		const Point& p = hist_[(histPos_ - i + kHist) % kHist];
		const double a0 = ago;
		ago += p.dt;
		if (p.dt <= 0.0f)
			break;
		const float x0 = tx (ago), x1 = tx (a0);
		if (p.state == 1)
			fillRect (D2D1::RectF (x0, r.top, x1 + 0.5f, r.bottom), kVoiceBg);
		else if (p.state == 2)
			fillRect (D2D1::RectF (x0, r.top, x1 + 0.5f, r.bottom), kCandBg);
		else if (p.state == 3)
			fillRect (D2D1::RectF (x0, r.top, x1 + 0.5f, r.bottom), kCutBg);
		level.push_back (D2D1::Point2F (x1, dy (p.levelDb)));
		if (p.refDb > -190.0f)
			ref.push_back (D2D1::Point2F (x1, dy (p.refDb - margin)));
	}
	const float fy = dy (floor);
	line (r.left, fy, r.right, fy, kFloorCol);
	if (ref.size () >= 2)
		strokePolyline (ref, kRef, 1.5f);
	if (level.size () >= 2)
		strokePolyline (level, kLevel, 1.2f);
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);

	const Point& now = hist_[(histPos_ - 1 + kHist) % kHist];
	swprintf (buf, 200, Madoi::tr (L"今下げている量 -%.1f dB   下げた回数 %d", L"Reducing -%.1f dB   breaths %d"), now.reduceDb, breaths_);
	drawText (buf, r.right - 360.0f, r.top + 4.0f, r.right - 8.0f, r.top + 20.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::Label);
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
	const D2D1_RECT_F b = listenButton (l);
	drawButton (*this, b, Madoi::tr (L"取り除いた音だけを聞く", L"Listen to removed only"), controller_->getParamNormalized (kParamListen) >= 0.5);
	drawText (Madoi::tr (L"遅延 約 96ms(先読みのため)", L"Latency approx. 96 ms (look-ahead)"), b.left, b.bottom + 6.0f, l.panelLeft - 12.0f, b.bottom + 22.0f,
	          labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiBreath プリセット (*.mbrt)\0*.mbrt\0", L"MadoiBreath preset (*.mbrt)\0*.mbrt\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mbrt";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiBreath", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiBreath", MB_OK | MB_ICONWARNING);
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
			if (inRect (listenButton (l), mouseX_, mouseY_))
			{
				const bool on = controller_->getParamNormalized (kParamListen) >= 0.5;
				editParam (controller_, kParamListen, on ? 0.0 : 1.0);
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
				if (inRect (listenButton (l), mouseX_, mouseY_))
					id = IDC_HAND;
				SetCursor (LoadCursorW (nullptr, id));
				return TRUE;
			}
			break;
		default: break;
	}
	return D2DView::handleMessage (msg, wp, lp);
}

} // namespace Breath
