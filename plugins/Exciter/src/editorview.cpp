// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "editorview.h"
#include "lang.h"

#include "dsp.h"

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

namespace Exciter {

namespace {
constexpr float kKnobSpacing = 84.0f;
constexpr double kMapLoHz = 500.0, kMapHiHz = 20000.0, kMapMaxDb = 12.0;
constexpr double kDrawRate = 48000.0; // 図はサンプルレート 48kHz として描く
constexpr float kMeterWidth = 150.0f;
const D2D1_COLOR_F kSource = {0.38f, 0.94f, 0.92f, 1.0f};
const D2D1_COLOR_F kHarm = {1.00f, 0.42f, 0.72f, 1.0f};
const D2D1_COLOR_F kAirCol = {0.98f, 0.74f, 0.26f, 1.0f};
const D2D1_COLOR_F kGuardCol = {0.62f, 0.58f, 0.98f, 1.0f};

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
    {kParamFreq, Madoi::tr (L"周波数", L"Freq"), 0.0},   {kParamAmount, Madoi::tr (L"倍音の量", L"Harmonics"), 0.0},      {kParamCharacter, Madoi::tr (L"性格", L"Character"), 0.0},
    {kParamAir, Madoi::tr (L"空気感", L"Air"), 0.0},    {kParamAirFreq, Madoi::tr (L"空気感の周波数", L"Air freq"), 0.0}, {kParamGuard, Madoi::tr (L"歯擦音ガード", L"Sibilance guard"), 0.0},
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
	l.meterLeft = std::max (l.left + 80.0f, l.panelLeft - 24.0f - kMeterWidth);
	l.right = l.meterLeft - 24.0f;
	l.top = 54.0f;
	l.bottom = std::max (l.top + 40.0f, l.ctrlTop - 24.0f);
	panel_.setBounds (l.panelLeft, l.width, 32.0f, l.height - 28.0f, l.height);
	return l;
}

//------------------------------------------------------------------------------
// 毎フレームの更新
//------------------------------------------------------------------------------
void EditorView::onFrame (double dt)
{
	computeLayout ();
	SharedState* s = controller_ ? controller_->shared () : nullptr;
	panel_.update (dt, s, controller_ && controller_->clipAutoClear ());
	float rel = -60.0f, guard = 0.0f;
	live_ = false;
	if (s)
	{
		const float h = s->extra[kExtraHarm].take ();
		const float in = s->extra[kExtraInput].take ();
		guard = s->extra[kExtraGuard].take ();
		// 声が小さいときは差を出さない(雑音どうしの差になるため)
		if (in > 0.0f && in - kOffset > -60.0f && h > 0.0f)
		{
			rel = std::clamp ((h - kOffset) - (in - kOffset), -60.0f, 0.0f);
			live_ = true;
		}
	}
	const float k = static_cast<float> (std::min (1.0, dt * 6.0));
	if (live_)
		harmRel_ += (rel - harmRel_) * k;
	guard_ = guard > guard_ ? guard : guard_ + (guard - guard_) * k;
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
		drawMeters (l);
		drawControls (l);
	}
	panel_.draw (*this, controller_ ? controller_->outputGainDb () : 0.0);
}

void EditorView::drawMap (const Layout& l)
{
	const D2D1_RECT_F r = mapRect (l);
	fillRect (r, Theme::PlotBottom);
	auto fx = [&] (double hz) {
		const double t = std::log (std::clamp (hz, kMapLoHz, kMapHiHz) / kMapLoHz) / std::log (kMapHiHz / kMapLoHz);
		return r.left + static_cast<float> (t) * (r.right - r.left);
	};
	auto dy = [&] (double db) {
		return r.bottom - static_cast<float> (std::clamp (db / kMapMaxDb, 0.0, 1.0)) * (r.bottom - r.top);
	};
	wchar_t buf[160];
	for (double hz : {500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0})
	{
		const float x = fx (hz);
		line (x, r.top, x, r.bottom, Theme::GridMinor);
		if (hz >= 1000.0)
			swprintf (buf, 160, L"%.0fk", hz / 1000.0);
		else
			swprintf (buf, 160, L"%.0f", hz);
		drawText (buf, x - 30.0f, r.bottom + 2.0f, x + 30.0f, r.bottom + 18.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	}
	for (int db = 0; db <= kMapMaxDb; db += 3)
	{
		const float y = dy (db);
		line (r.left, y, r.right, y, db == 0 ? Theme::GridMajor : Theme::GridMinor);
		swprintf (buf, 160, L"+%d dB", db);
		drawText (buf, r.left - 54.0f, y - 8.0f, r.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::LabelDim);
	}
	drawText (Madoi::tr (L"水色 = 元にする帯域、桃色 = 倍音が出る所(高さ = 量)、黄色 = 空気感", L"cyan = source band, pink = where harmonics appear (height = amount), yellow = air"), r.left, r.top - 18.0f, r.right,
	          r.top - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	const bool bypass = controller_->getParamNormalized (kParamBypass) >= 0.5;
	const double freq = std::min (controller_->plain (kParamFreq), sourceTopHz (kDrawRate) * 0.8);
	const double top = sourceTopHz (kDrawRate);
	const double amount = controller_->plain (kParamAmount) * 0.01;
	const double air = controller_->plain (kParamAir);
	const double airFreq = controller_->plain (kParamAirFreq);
	const float alpha = bypass ? 0.3f : 1.0f;

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	D2D1_COLOR_F c = kSource;
	c.a = 0.22f * alpha;
	fillRect (D2D1::RectF (fx (freq), r.top, fx (top), r.bottom), c);
	if (amount > 0.0)
	{
		c = kHarm;
		c.a = 0.35f * alpha;
		const float h = static_cast<float> (amount) * (r.bottom - r.top) * 0.5f;
		fillRect (D2D1::RectF (fx (2.0 * freq), r.bottom - h, fx (std::min (3.0 * top, kDrawRate * 0.5)), r.bottom), c);
	}
	// 空気感
	std::vector<D2D1_POINT_2F> pts;
	for (int i = 0; i <= 200; ++i)
	{
		const double hz = kMapLoHz * std::pow (kMapHiHz / kMapLoHz, i / 200.0);
		pts.push_back (D2D1::Point2F (fx (hz), dy (Dsp::shelfDb (hz, airFreq, air, kDrawRate))));
	}
	c = kAirCol;
	c.a = alpha;
	strokePolyline (pts, c, 2.0f);
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);
}

void EditorView::drawMeters (const Layout& l)
{
	const float x0 = l.meterLeft, x1 = l.meterLeft + kMeterWidth;
	wchar_t buf[96];
	auto bar = [&] (float y, const wchar_t* title, float frac, const wchar_t* value, const D2D1_COLOR_F& col) {
		drawText (title, x0, y, x1, y + 16.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
		const D2D1_RECT_F b = D2D1::RectF (x0, y + 20.0f, x1, y + 34.0f);
		fillRect (b, Theme::PlotBottom);
		fillRect (D2D1::RectF (x0, b.top, x0 + std::clamp (frac, 0.0f, 1.0f) * kMeterWidth, b.bottom), col);
		brush ()->SetColor (Theme::GridMajor);
		rt ()->DrawRectangle (b, brush (), 1.0f);
		drawText (value, x0, y + 36.0f, x1, y + 52.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::Label);
	};
	if (live_)
		swprintf (buf, 96, Madoi::tr (L"声との差 %.1f dB", L"vs. voice %.1f dB"), harmRel_);
	else
		swprintf (buf, 96, Madoi::tr (L"声との差 ―", L"vs. voice ―"));
	bar (l.top, Madoi::tr (L"足している倍音", L"Added harmonics"), live_ ? (harmRel_ + 48.0f) / 48.0f : 0.0f, buf, kHarm);
	swprintf (buf, 96, L"-%.1f dB", guard_);
	const float gmax = static_cast<float> (std::max (1.0, controller_->plain (kParamGuard)));
	bar (l.top + 70.0f, Madoi::tr (L"歯擦音で下げている量", L"Sibilance reduction"), guard_ / gmax, buf, kGuardCol);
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
	const float tx = l.left - 10.0f + kKnobs * kKnobSpacing - 20.0f;
	drawText (Madoi::tr (L"性格: 0% = 2 倍音だけ(やわらかい)、100% = 3 倍音だけ(はっきり)", L"Character: 0% = 2nd harmonic only (soft), 100% = 3rd only (crisp)"), tx, l.ctrlTop + 30.0f,
	          l.panelLeft - 12.0f, l.ctrlTop + 66.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	drawText (Madoi::tr (L"歯擦音ガード: サ行が強い間は倍音を減らす", L"Sibilance guard: fewer harmonics while \"s\" sounds are strong"), tx, l.ctrlTop + 66.0f, l.panelLeft - 12.0f,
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiExciter プリセット (*.mexc)\0*.mexc\0", L"MadoiExciter preset (*.mexc)\0*.mexc\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mexc";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiExciter", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiExciter", MB_OK | MB_ICONWARNING);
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
				LPCWSTR id = IDC_ARROW;
				if (panel_.knobDragging () || panel_.hitKnob (mouseX_, mouseY_) || draggingKnob () ||
				    knobAt (mouseX_, mouseY_))
					id = IDC_SIZENS;
				else if (inRect (presetRect (), mouseX_, mouseY_))
					id = IDC_HAND;
				SetCursor (LoadCursorW (nullptr, id));
				return TRUE;
			}
			break;
		default: break;
	}
	return D2DView::handleMessage (msg, wp, lp);
}

} // namespace Exciter
