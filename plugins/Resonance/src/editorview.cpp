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

namespace Resonance {

namespace {
constexpr float kKnobSpacing = 84.0f;
constexpr double kAxisLoHz = 400.0, kAxisHiHz = 14000.0;
const D2D1_COLOR_F kCutCol = {1.00f, 0.42f, 0.72f, 0.85f};
const D2D1_COLOR_F kRangeCol = {0.55f, 0.60f, 1.00f, 0.10f};
const D2D1_COLOR_F kLampOn = {0.36f, 0.62f, 1.00f, 1.0f};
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
    {kParamAmount, Madoi::tr (L"量", L"Amount"), 0.0},
    {kParamSens, Madoi::tr (L"敏感さ", L"Sensitivity"), 0.0},
    {kParamLookahead, Madoi::tr (L"先読み", L"Lookahead"), 0.0},
    {kParamRangeLow, Madoi::tr (L"帯域の下限", L"Range low"), 0.0},
    {kParamRangeHigh, Madoi::tr (L"帯域の上限", L"Range high"), 0.0},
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
	return D2D1::RectF (x, l.ctrlTop + 26.0f, x + 200.0f, l.ctrlTop + 54.0f);
}

//------------------------------------------------------------------------------
// 毎フレームの更新
//------------------------------------------------------------------------------
void EditorView::onFrame (double dt)
{
	computeLayout ();
	SharedState* s = controller_ ? controller_->shared () : nullptr;
	panel_.update (dt, s, controller_ && controller_->clipAutoClear ());
	if (s)
	{
		const bool alive = s->extra[kExtraLevel].take () > 0.0f; // 音が来ている(処理が動いている)
		for (int b = 0; b < kBands; ++b)
		{
			const float v = s->extra[kExtraCut0 + b].take ();
			// 上がるときはすぐ、戻るときは 1 秒で 15dB
			cut_[b] = std::max (alive ? v : 0.0f, cut_[b] - static_cast<float> (15.0 * dt));
			if (cut_[b] >= peak_[b])
			{
				peak_[b] = cut_[b];
				peakHold_[b] = 1.5;
			}
			else if ((peakHold_[b] -= dt) <= 0.0)
				peak_[b] = std::max (0.0f, peak_[b] - static_cast<float> (5.0 * dt));
		}
		const float h = s->extra[kExtraHold].take ();
		if (alive)
			hold_ = h;
	}
	limitRange ();
}

// 帯域の上限を下限の 2 倍以上に保つ(動かしている方に合わせて、もう一方を動かす)
void EditorView::limitRange ()
{
	if (!controller_)
		return;
	const double lo = controller_->plain (kParamRangeLow), hi = controller_->plain (kParamRangeHigh);
	if (hi >= lo * kMinRangeRatio - 0.5)
		return;
	ParamKnob* k = draggingKnob ();
	const bool movingLow = k && k->id () == kParamRangeLow;
	if (movingLow)
	{
		const double newHi = std::min (kSpecRangeHigh.max, lo * kMinRangeRatio);
		controller_->setPlain (kParamRangeHigh, newHi);
		if (newHi < lo * kMinRangeRatio)
			controller_->setPlain (kParamRangeLow, newHi / kMinRangeRatio);
	}
	else
	{
		const double newLo = std::max (kSpecRangeLow.min, hi / kMinRangeRatio);
		controller_->setPlain (kParamRangeLow, newLo);
		if (newLo > hi / kMinRangeRatio)
			controller_->setPlain (kParamRangeHigh, newLo * kMinRangeRatio);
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
	auto fx = [&] (double hz) {
		return r.left + static_cast<float> (std::log (hz / kAxisLoHz) / std::log (kAxisHiHz / kAxisLoHz)) * (r.right - r.left);
	};
	auto cy = [&] (double db) { return r.top + static_cast<float> (std::clamp (db / kMaxCutDb, 0.0, 1.0)) * (r.bottom - r.top); };
	wchar_t buf[200];
	// 対象帯域
	double lo, hi;
	effectiveRange (controller_->plain (kParamRangeLow), controller_->plain (kParamRangeHigh), lo, hi);
	fillRect (D2D1::RectF (fx (lo), r.top, fx (hi), r.bottom), kRangeCol);
	// 目盛り
	for (double db = 0.0; db <= kMaxCutDb + 0.1; db += 2.0)
	{
		const float y = cy (db);
		line (r.left, y, r.right, y, Theme::GridMinor);
		swprintf (buf, 200, L"-%.0f dB", db);
		drawText (buf, r.left - 54.0f, y - 8.0f, r.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::LabelDim);
	}
	const double ticks[] = {500, 1000, 2000, 3000, 5000, 8000, 12000};
	for (double hz : ticks)
	{
		const float x = fx (hz);
		line (x, r.top, x, r.bottom, Theme::GridMinor);
		if (hz >= 1000.0)
			swprintf (buf, 200, L"%gk", hz / 1000.0);
		else
			swprintf (buf, 200, L"%g", hz);
		drawText (buf, x - 24.0f, r.bottom + 2.0f, x + 24.0f, r.bottom + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
		          Theme::LabelDim);
	}
	drawText (Madoi::tr (L"網掛け = 対象帯域(6 バンドに等分)、桃色の棒 = 今のカット量(上から下へ)、白い線 = 直近の最大",
	                     L"shaded = target range (6 bands), pink bar = current cut (downward), white line = recent peak"),
	          r.left, r.top - 18.0f, r.right, r.top - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	// バンドごとのカット量
	const double ratio = std::pow (hi / lo, 1.0 / kBands);
	float sum = 0.0f, mx = 0.0f;
	for (int b = 0; b < kBands; ++b)
	{
		const double e0 = lo * std::pow (ratio, b), e1 = e0 * ratio;
		const float x0 = fx (e0) + 2.0f, x1 = fx (e1) - 2.0f;
		line (fx (e0), r.top, fx (e0), r.bottom, Theme::GridMajor, 0.5f);
		if (cut_[b] > 0.02f)
			fillRect (D2D1::RectF (x0, r.top, x1, cy (cut_[b])), kCutCol);
		if (peak_[b] > 0.05f)
			line (x0, cy (peak_[b]), x1, cy (peak_[b]), Theme::Label, 1.5f);
		sum += cut_[b];
		mx = std::max (mx, cut_[b]);
	}
	line (fx (hi), r.top, fx (hi), r.bottom, Theme::GridMajor, 0.5f);
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);
	swprintf (buf, 200, Madoi::tr (L"カット 合計 -%.1f dB / 最大 -%.1f dB", L"Cut total -%.1f dB / max -%.1f dB"), sum, mx);
	drawText (buf, r.right - 360.0f, r.bottom - 22.0f, r.right - 8.0f, r.bottom - 4.0f, readoutFormat (),
	          DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::Label);
	// 無声音・無音で止めている
	const bool held = hold_ > 0.9f;
	const float lx = r.left + 14.0f, ly = r.bottom - 13.0f;
	brush ()->SetColor (held ? kLampOn : kLampOff);
	rt ()->FillEllipse (D2D1::Ellipse (D2D1::Point2F (lx, ly), 6.0f, 6.0f), brush ());
	drawText (Madoi::tr (L"サ行・息・無音のため止めている", L"Held (sibilant / breath / silence)"), lx + 12.0f, ly - 8.0f,
	          lx + 320.0f, ly + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, held ? Theme::Label : Theme::LabelDim);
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
	drawButton (*this, b, Madoi::tr (L"抑えている成分だけを聞く", L"Detector listen"),
	            controller_->getParamNormalized (kParamListen) >= 0.5);
	wchar_t buf[200];
	swprintf (buf, 200, Madoi::tr (L"遅延 %d ms(先読み)", L"Latency %d ms (lookahead)"),
	          lookaheadMsOf (controller_->plain (kParamLookahead)));
	drawText (buf, b.left, b.bottom + 8.0f, l.panelLeft - 8.0f, b.bottom + 26.0f, readoutFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	          Theme::Label);
	drawText (Madoi::tr (L"再生中に先読みを変えると音が一瞬途切れる", L"Changing lookahead while playing drops audio briefly"),
	          b.left, b.bottom + 28.0f, l.panelLeft - 8.0f, b.bottom + 44.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	          Theme::LabelDim);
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiResonance プリセット (*.mres)\0*.mres\0", L"MadoiResonance preset (*.mres)\0*.mres\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mres";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiResonance", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiResonance", MB_OK | MB_ICONWARNING);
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

} // namespace Resonance
