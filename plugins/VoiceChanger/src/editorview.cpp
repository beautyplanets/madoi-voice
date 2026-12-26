// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "editorview.h"

#include "theme.h"
#include "util.h"
#include "voiceengine.h"

#include <commdlg.h>
#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>
#include "lang.h"

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Madoi;

namespace VoiceChanger {

namespace {
constexpr float kKnobSpacing = 84.0f;
constexpr double kMinHz = 40.0, kMaxHz = 1000.0;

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
    {kParamPitch, Madoi::tr (L"ピッチ", L"Pitch"), 0.0},          {kParamFormant, Madoi::tr (L"フォルマント", L"Formant"), 1.0 / 3.0},
    {kParamLift, Madoi::tr (L"きしみ声の補正", L"Creak fix"), 0.0},  {kParamH1, L"H1", 1.0 / 3.0},
    {kParamH2, L"H2", 2.0 / 3.0},           {kParamLowShelf, Madoi::tr (L"胸声 400Hz↓", L"Chest 400Hz↓"), 2.0 / 3.0},
    {kParamHighShelf, Madoi::tr (L"高域 3kHz↑", L"Highs 3kHz↑"), 2.0 / 3.0}, {kParamBreath, Madoi::tr (L"息", L"Breath"), 0.0},
    {kParamHpf, Madoi::tr (L"低域カット", L"Low cut"), 0.0},        {kParamMix, Madoi::tr (L"ミックス", L"Mix"), 0.0},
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
	l.left = 44.0f;
	l.top = 40.0f;
	l.right = std::max (l.left + 40.0f, l.panelLeft - 16.0f);
	l.ctrlTop = l.height - 112.0f;
	l.bottom = std::max (l.top + 40.0f, l.ctrlTop - 26.0f);
	panel_.setBounds (l.panelLeft, l.width, 32.0f, l.height - 28.0f, l.height);
	return l;
}

float EditorView::hzToY (const Layout& l, double hz) const
{
	const double t = std::log (std::clamp (hz, kMinHz, kMaxHz) / kMinHz) / std::log (kMaxHz / kMinHz);
	return l.bottom - static_cast<float> (t) * (l.bottom - l.top);
}

void EditorView::onFrame (double dt)
{
	computeLayout ();
	SharedState* sh = controller_ ? controller_->shared () : nullptr;
	panel_.update (dt, sh, controller_ && controller_->clipAutoClear ());
	inHist_[histPos_] = sh ? sh->extra[kExtraInF0].take () : 0.0f;
	outHist_[histPos_] = sh ? sh->extra[kExtraOutF0].take () : 0.0f;
	histPos_ = (histPos_ + 1) % kHistory;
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
		drawGraph (l);
		drawControls (l);
	}
	panel_.draw (*this, controller_ ? controller_->outputGainDb () : 0.0);
}

void EditorView::drawGraph (const Layout& l)
{
	const D2D1_RECT_F r = D2D1::RectF (l.left, l.top, l.right, l.bottom);
	fillRect (r, Theme::PlotBottom);
	wchar_t buf[96];

	// 横線: A1〜A5(と 50 / 100 / 200 / 500Hz の目盛り)
	const struct
	{
		double hz;
		const wchar_t* text;
	} marks[] = {{55.0, L"A1"}, {110.0, L"A2"}, {220.0, L"A3"}, {440.0, L"A4"}, {880.0, L"A5"}};
	for (const auto& m : marks)
	{
		const float y = hzToY (l, m.hz);
		line (l.left, y, l.right, y, Theme::GridMajor);
		drawText (m.text, 0.0f, y - 8.0f, l.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::LabelDim);
	}
	const double minor[] = {50, 70, 100, 150, 200, 300, 500, 700};
	for (double hz : minor)
	{
		const float y = hzToY (l, hz);
		line (l.left, y, l.right, y, Theme::GridMinor);
	}

	// 軌跡(右端が今)。0 は無声なので線を切る
	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	const float dx = (l.right - l.left) / (kHistory - 1);
	auto trace = [&] (const float* hist, const D2D1_COLOR_F& color, float width) {
		std::vector<D2D1_POINT_2F> pts;
		for (int i = 0; i < kHistory; ++i)
		{
			const float v = hist[(histPos_ + i) % kHistory];
			if (v > 1.0f)
				pts.push_back (D2D1::Point2F (l.left + i * dx, hzToY (l, v)));
			else if (!pts.empty ())
			{
				if (pts.size () > 1)
					strokePolyline (pts, color, width);
				else
				{
					brush ()->SetColor (color);
					rt ()->FillEllipse (D2D1::Ellipse (pts[0], width, width), brush ());
				}
				pts.clear ();
			}
		}
		if (pts.size () > 1)
			strokePolyline (pts, color, width);
	};
	trace (inHist_, Theme::InLine, 1.5f);
	trace (outHist_, Theme::SpecLine, 2.0f);
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);

	// 凡例と、いまの値・遅延
	const float latest = outHist_[(histPos_ + kHistory - 1) % kHistory];
	const float latestIn = inHist_[(histPos_ + kHistory - 1) % kHistory];
	wchar_t note[48] = L"-", noteIn[48] = L"-";
	if (latest > 1.0f)
		formatNote (note, 48, latest, false);
	if (latestIn > 1.0f)
		formatNote (noteIn, 48, latestIn, false);
	const double sr = controller_ && controller_->shared () ? controller_->shared ()->sampleRate.load () : 48000.0;
	const double latMs = 1000.0 * VoiceEngine::latencySamplesFor (sr) / sr;
	swprintf (buf, 96, Madoi::tr (L"入力 %ls → 変換後 %ls     遅延 %.0f ms", L"Input %ls → Output %ls     Latency %.0f ms"), noteIn, note, latMs);
	drawText (buf, l.left + 350.0f, 8.0f, l.right, 28.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
	          Theme::Label);
	drawText (Madoi::tr (L"■ 入力の高さ", L"■ Input pitch"), l.left + 8.0f, l.top + 4.0f, l.left + 140.0f, l.top + 20.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::InLine);
	drawText (Madoi::tr (L"■ 変換後の高さ", L"■ Output pitch"), l.left + 120.0f, l.top + 4.0f, l.left + 260.0f, l.top + 20.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::SpecLine);
	drawText (Madoi::tr (L"直近 7 秒(右端が今。遅延のぶん遅れて表示される)", L"Last 7 s (right edge is now; delayed by the latency)"), l.left, l.bottom + 3.0f, l.right, l.bottom + 19.0f,
	          labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::LabelDim);
}

void EditorView::drawControls (const Layout& l)
{
	fillRect (D2D1::RectF (0.0f, l.ctrlTop, l.panelLeft, l.height), Theme::PanelBackground);
	line (0.0f, l.ctrlTop, l.panelLeft, l.ctrlTop, Theme::GridMajor);
	const float cy = l.ctrlTop + 58.0f;
	for (int i = 0; i < kKnobs; ++i)
	{
		knobs_[i].setCenter (l.left + 6.0f + i * kKnobSpacing, cy);
		knobs_[i].draw (*this, controller_, Theme::Accent);
	}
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiVoiceChanger プリセット (*.mvch)\0*.mvch\0", L"MadoiVoiceChanger preset (*.mvch)\0*.mvch\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mvch";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiVoiceChanger", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiVoiceChanger",
					             MB_OK | MB_ICONWARNING);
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
	computeLayout ();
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
			computeLayout ();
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
			computeLayout ();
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
			computeLayout ();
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
				computeLayout ();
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

} // namespace VoiceChanger
