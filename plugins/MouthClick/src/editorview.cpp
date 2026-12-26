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

namespace MouthClick {

namespace {
constexpr float kKnobSpacing = 84.0f;
constexpr double kMapMinDb = -100.0, kMapMaxDb = -10.0;
constexpr double kLampHoldSec = 0.25; // 数 ms の減衰でもランプが見えるように
const D2D1_COLOR_F kRepairCol = {1.00f, 0.42f, 0.72f, 0.85f};
const D2D1_COLOR_F kSkipCol = {0.36f, 0.62f, 1.00f, 0.85f};
const D2D1_COLOR_F kHigh = {0.92f, 0.94f, 0.98f, 1.0f};
const D2D1_COLOR_F kThresh = {0.98f, 0.86f, 0.30f, 0.85f};
const D2D1_COLOR_F kLampOn = {1.00f, 0.36f, 0.62f, 1.0f};
const D2D1_COLOR_F kLampOff = {0.22f, 0.20f, 0.34f, 1.0f};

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
    {kParamSens, Madoi::tr (L"敏感さ", L"Sensitivity"), 0.0},
    {kParamAmount, Madoi::tr (L"減衰の深さ", L"Amount"), 0.0},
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
		const bool rep = s->extra[kExtraRepair].take () >= 0.5f;
		const float cnt = s->extra[kExtraCount].take ();
		const float skp = s->extra[kExtraSkipped].take ();
		const float hi = s->extra[kExtraHigh].take ();
		const float th = s->extra[kExtraThresh].take ();
		// 音が来ていない(処理が止まっている)フレームは前の値
		if (hi > 0.0f)
		{
			lastHigh_ = hi - kOffset;
			const int n = static_cast<int> (cnt + 0.5f), k = static_cast<int> (skp + 0.5f);
			if (baseCount_ < 0 || n < baseCount_)
				baseCount_ = n; // 開いたとき、または処理がやり直されたとき
			if (baseSkipped_ < 0 || k < baseSkipped_)
				baseSkipped_ = k;
			p.repair = rep;
			p.skipped = k > lastSkipped_ && lastSkipped_ >= baseSkipped_;
			lastCount_ = n;
			lastSkipped_ = k;
		}
		if (th > 0.0f)
			lastThresh_ = th - kOffset;
	}
	p.highDb = lastHigh_;
	p.threshDb = lastThresh_;
	lampHold_ = p.repair ? kLampHoldSec : std::max (0.0, lampHold_ - dt);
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
		const bool song = controller_->getParamNormalized (kParamMode) >= 0.5;
		drawButton (*this, modeButton (0), Madoi::tr (L"Talk(配信)", L"Talk (live)"), !song);
		drawButton (*this, modeButton (1), Madoi::tr (L"Song(収録)", L"Song (record)"), song);
		swprintf (buf, 200, Madoi::tr (L"遅延 %.0fms。切り替えると音が一瞬途切れる", L"Latency %.0f ms. Switching drops audio briefly"),
		          lookaheadMs (song ? kModeSong : kModeTalk));
		drawText (buf, modeButton (1).right + 12.0f, 9.0f, l.panelLeft - 8.0f, 25.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
		          Theme::LabelDim);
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
	for (int db = static_cast<int> (kMapMaxDb); db >= kMapMinDb; db -= 15)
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
	drawText (Madoi::tr (L"白 = 2.5kHz 以上のレベル、黄色 = 発動のしきい値、桃色の線 = 減衰した所、青の線 = 子音とみなして残した所",
	                     L"white = level above 2.5 kHz, yellow = trigger threshold, pink = attenuated, blue = kept as consonant"),
	          r.left, r.top - 18.0f, r.right, r.top - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	double ago = 0.0;
	std::vector<D2D1_POINT_2F> hi, th;
	for (int i = 1; i <= kHist && ago <= kSpanSec; ++i)
	{
		const Point& p = hist_[(histPos_ - i + kHist) % kHist];
		const double a0 = ago;
		ago += p.dt;
		if (p.dt <= 0.0f)
			break;
		const float x1 = tx (a0);
		// 数 ms の出来事なので、幅を持たせた縦線で示す
		if (p.repair)
			fillRect (D2D1::RectF (x1 - 1.5f, r.top, x1 + 1.5f, r.bottom), kRepairCol);
		if (p.skipped)
			fillRect (D2D1::RectF (x1 - 1.0f, r.top, x1 + 1.0f, r.bottom), kSkipCol);
		if (p.highDb > -190.0f)
			hi.push_back (D2D1::Point2F (x1, dy (p.highDb)));
		if (p.threshDb > -190.0f)
			th.push_back (D2D1::Point2F (x1, dy (p.threshDb)));
	}
	if (th.size () >= 2)
		strokePolyline (th, kThresh, 1.2f);
	if (hi.size () >= 2)
		strokePolyline (hi, kHigh, 1.2f);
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
	const D2D1_RECT_F b = listenButton (l);
	drawButton (*this, b, Madoi::tr (L"検出した区間だけを聞く", L"Detector listen"),
	            controller_->getParamNormalized (kParamListen) >= 0.5);

	// 減衰中ランプ
	const float lx = b.right + 34.0f, ly = l.ctrlTop + 20.0f;
	const bool lit = lampHold_ > 0.0;
	brush ()->SetColor (lit ? kLampOn : kLampOff);
	rt ()->FillEllipse (D2D1::Ellipse (D2D1::Point2F (lx, ly), 9.0f, 9.0f), brush ());
	brush ()->SetColor (Theme::ButtonEdge);
	rt ()->DrawEllipse (D2D1::Ellipse (D2D1::Point2F (lx, ly), 9.0f, 9.0f), brush (), 1.0f);
	drawText (Madoi::tr (L"減衰中", L"Attenuating"), lx + 16.0f, ly - 8.0f, lx + 140.0f, ly + 8.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, lit ? Theme::Label : Theme::LabelDim);

	// 回数(画面を開いてから)
	wchar_t buf[160];
	const int n = baseCount_ < 0 ? 0 : lastCount_ - baseCount_;
	const int k = baseSkipped_ < 0 ? 0 : lastSkipped_ - baseSkipped_;
	swprintf (buf, 160, Madoi::tr (L"減衰した回数 %d", L"Attenuated %d"), n);
	drawText (buf, lx - 9.0f, l.ctrlTop + 42.0f, l.panelLeft - 12.0f, l.ctrlTop + 60.0f, readoutFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::Label);
	swprintf (buf, 160, Madoi::tr (L"子音とみなして残した回数 %d", L"Kept as consonant %d"), k);
	drawText (buf, lx - 9.0f, l.ctrlTop + 66.0f, l.panelLeft - 12.0f, l.ctrlTop + 82.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	drawText (Madoi::tr (L"(画面を開いてから)", L"(since the editor opened)"), lx - 9.0f, l.ctrlTop + 84.0f, l.panelLeft - 12.0f,
	          l.ctrlTop + 100.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiMouthClick プリセット (*.mclk)\0*.mclk\0", L"MadoiMouthClick preset (*.mclk)\0*.mclk\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mclk";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiMouthClick", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiMouthClick", MB_OK | MB_ICONWARNING);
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
				if (inRect (modeButton (i), mouseX_, mouseY_))
				{
					editParam (controller_, kParamMode, i);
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
				else if (inRect (presetRect (), mouseX_, mouseY_) || inRect (modeButton (0), mouseX_, mouseY_) ||
				         inRect (modeButton (1), mouseX_, mouseY_))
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

} // namespace MouthClick
