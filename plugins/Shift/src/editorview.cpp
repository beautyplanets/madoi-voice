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

namespace Shift {

namespace {
constexpr float kKnobSpacing = 84.0f;
constexpr double kSpan = 15.0; // グラフの縦: 中心 ±15 半音
const D2D1_COLOR_F kInColor = {0.70f, 0.64f, 0.98f, 1.0f};
const D2D1_COLOR_F kOutColor = {0.38f, 0.94f, 0.92f, 1.0f};
const D2D1_COLOR_F kTonicLine = {1.00f, 0.42f, 0.72f, 0.45f};

const wchar_t* const kNoteNames[12] = {L"C", L"C#", L"D", L"D#", L"E", L"F", L"F#", L"G", L"G#", L"A", L"A#", L"B"};
const int kShifts[12] = {-24, -12, -7, -5, -3, 0, 3, 4, 5, 7, 12, 24};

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
    {kParamSemitones, Madoi::tr (L"半音", L"Semitones"), 0.5},        {kParamFine, Madoi::tr (L"細かく(セント)", L"Fine (cents)"), 0.5}, {kParamFormant, Madoi::tr (L"フォルマント追従", L"Formant follow"), 0.0},
    {kParamMix, Madoi::tr (L"動かした声の割合", L"Mix"), 0.0}, {kParamSensitivity, Madoi::tr (L"感度", L"Sensitivity"), 0.0},
};

void noteName (wchar_t* buf, size_t size, int note)
{
	swprintf (buf, size, L"%ls%d", kNoteNames[((note % 12) + 12) % 12], note / 12 - 1);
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
	l.infoLeft = l.panelLeft - 170.0f;
	l.ctrlTop = l.height - 130.0f;
	l.left = 46.0f;
	l.right = std::max (l.left + 40.0f, l.infoLeft - 16.0f);
	l.top = 52.0f;
	l.bottom = std::max (l.top + 40.0f, l.ctrlTop - 14.0f);
	panel_.setBounds (l.panelLeft, l.width, 32.0f, l.height - 28.0f, l.height);
	return l;
}

D2D1_RECT_F EditorView::shiftButton (const Layout& l, int k) const
{
	const float x = l.left + 4.0f + (k % 6) * 46.0f, y = l.ctrlTop + 26.0f + (k / 6) * 32.0f;
	return D2D1::RectF (x, y, x + 42.0f, y + 26.0f);
}

float EditorView::noteToY (const Layout& l, double note) const
{
	const double t = 0.5 - (note - center_) / (2.0 * kSpan);
	return l.top + static_cast<float> (t) * (l.bottom - l.top);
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
		const float in = s->extra[kExtraIn].take ();
		const float out = s->extra[kExtraOut].take ();
		if (in > 0.0f)
		{
			inNote_ = in;
			outNote_ = out;
			quietFor_ = 0.0;
			accIn_ = std::max (accIn_, in);
			accOut_ = std::max (accOut_, out);
			// 縦の中心は、入力と出力の真ん中へゆっくり寄せる(はみ出しそうなら速く)
			const double mid = 0.5 * (in + out);
			const double d = mid - center_;
			const double k = std::fabs (d) > kSpan * 0.6 ? 4.0 : 0.4;
			center_ += d * std::min (1.0, dt * k);
		}
		else
			quietFor_ += dt;
	}
	histAcc_ += std::min (dt, 0.5);
	while (histAcc_ >= 1.0 / 30.0)
	{
		histAcc_ -= 1.0 / 30.0;
		histIn_[histPos_] = accIn_;
		histOut_[histPos_] = accOut_;
		histPos_ = (histPos_ + 1) % kHistory;
		accIn_ = accOut_ = 0.0f;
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
		drawGraph (l);
		drawInfo (l);
		drawControls (l);
	}
	panel_.draw (*this, controller_ ? controller_->outputGainDb () : 0.0);
}

void EditorView::drawGraph (const Layout& l)
{
	const D2D1_RECT_F r = graphRect (l);
	fillRect (r, Theme::PlotBottom);
	wchar_t buf[64];
	const int lo = static_cast<int> (std::floor (center_ - kSpan)), hi = static_cast<int> (std::ceil (center_ + kSpan));
	for (int n = lo; n <= hi; ++n)
	{
		const float y = noteToY (l, n);
		if (y < r.top || y > r.bottom)
			continue;
		const bool c = ((n % 12) + 12) % 12 == 0;
		line (r.left, y, r.right, y, c ? kTonicLine : Theme::GridMinor);
		if (c)
		{
			noteName (buf, 64, n);
			drawText (buf, r.left - 42.0f, y - 8.0f, r.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
			          Theme::Accent);
		}
	}
	drawText (Madoi::tr (L"直近 8 秒の音程(紫 = 入力、青緑 = 動かした後。横線 = 半音、ピンク = C)", L"Last 8 s pitch (purple = input, teal = shifted; lines = semitones, pink = C)"), r.left, r.top - 18.0f,
	          r.right, r.top - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	const float w = (r.right - r.left) / kHistory;
	for (int pass = 0; pass < 2; ++pass)
	{
		const float* h = pass == 0 ? histIn_ : histOut_;
		const D2D1_COLOR_F col = pass == 0 ? kInColor : kOutColor;
		std::vector<D2D1_POINT_2F> pts;
		for (int i = 0; i < kHistory; ++i)
		{
			const int k = (histPos_ + i) % kHistory;
			if (h[k] > 0.0f)
				pts.push_back (D2D1::Point2F (r.left + (i + 0.5f) * w, noteToY (l, h[k])));
			else if (!pts.empty ())
			{
				strokePolyline (pts, col, pass == 0 ? 1.5f : 2.0f);
				pts.clear ();
			}
		}
		if (pts.size () > 1)
			strokePolyline (pts, col, pass == 0 ? 1.5f : 2.0f);
	}
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);
}

void EditorView::drawInfo (const Layout& l)
{
	const float x0 = l.infoLeft, x1 = l.panelLeft - 12.0f;
	wchar_t buf[96], name[32];
	const bool singing = quietFor_ < 0.3;
	const int semi = semitonesOf (controller_->plain (kParamSemitones));
	const double fine = controller_->plain (kParamFine);
	swprintf (buf, 96, Madoi::tr (L"%+d 半音 %+.0f セント", L"%+d st %+.0f cents"), semi, fine);
	drawText (Madoi::tr (L"動かす量", L"Shift"), x0, l.top, x1, l.top + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	drawText (buf, x0, l.top + 20.0f, x1, l.top + 44.0f, readoutFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::Accent);
	drawText (Madoi::tr (L"今の音", L"Current note"), x0, l.top + 56.0f, x1, l.top + 74.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	if (singing)
	{
		noteName (name, 32, static_cast<int> (std::lround (inNote_)));
		drawText (name, x0, l.top + 76.0f, x1, l.top + 100.0f, readoutFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, kInColor);
		noteName (name, 32, static_cast<int> (std::lround (outNote_)));
		swprintf (buf, 96, L"→ %ls", name);
		drawText (buf, x0, l.top + 104.0f, x1, l.top + 128.0f, readoutFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, kOutColor);
	}
	else
		drawText (L"─", x0, l.top + 76.0f, x1, l.top + 100.0f, readoutFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
		          Theme::LabelDim);
	drawText (Madoi::tr (L"遅延 約 22 ms", L"Latency approx. 22 ms"), x0, l.bottom - 36.0f, x1, l.bottom - 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	          Theme::LabelDim);
	drawText (Madoi::tr (L"検出 70〜1000 Hz", L"Detects 70–1000 Hz"), x0, l.bottom - 18.0f, x1, l.bottom, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	          Theme::LabelDim);
}

void EditorView::drawControls (const Layout& l)
{
	fillRect (D2D1::RectF (0.0f, l.ctrlTop, l.panelLeft, l.height), Theme::PanelBackground);
	line (0.0f, l.ctrlTop, l.panelLeft, l.ctrlTop, Theme::GridMajor);
	const int semi = semitonesOf (controller_->plain (kParamSemitones));
	drawText (Madoi::tr (L"動かす量(半音)", L"Shift (semitones)"), shiftButton (l, 0).left, l.ctrlTop + 6.0f, shiftButton (l, 0).left + 200.0f,
	          l.ctrlTop + 22.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	wchar_t buf[16];
	for (int k = 0; k < 12; ++k)
	{
		swprintf (buf, 16, kShifts[k] == 0 ? L"0" : L"%+d", kShifts[k]);
		drawButton (*this, shiftButton (l, k), buf, kShifts[k] == semi);
	}
	const float kx = shiftButton (l, 5).right + 60.0f;
	for (int i = 0; i < kKnobs; ++i)
	{
		knobs_[i].setCenter (kx + i * kKnobSpacing, l.ctrlTop + 60.0f);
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiShift プリセット (*.mshf)\0*.mshf\0", L"MadoiShift preset (*.mshf)\0*.mshf\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mshf";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiShift", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiShift", MB_OK | MB_ICONWARNING);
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
			for (int k = 0; k < 12; ++k)
				if (inRect (shiftButton (l, k), mouseX_, mouseY_))
				{
					controller_->setPlain (kParamSemitones, kShifts[k]);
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
				for (int k = 0; k < 12; ++k)
					if (inRect (shiftButton (l, k), mouseX_, mouseY_))
						id = IDC_HAND;
				SetCursor (LoadCursorW (nullptr, id));
				return TRUE;
			}
			break;
		default: break;
	}
	return D2DView::handleMessage (msg, wp, lp);
}

} // namespace Shift
