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

namespace Saturator {

namespace {
constexpr float kKnobSpacing = 84.0f;
constexpr double kMapMinDb = -72.0, kMapMaxDb = 0.0;
constexpr double kCurveRange = 1.0; // 曲線の図の入力の範囲(振幅 ±1)
const D2D1_COLOR_F kIn = {0.92f, 0.94f, 0.98f, 1.0f};
const D2D1_COLOR_F kOut = {1.00f, 0.42f, 0.72f, 1.0f};
const D2D1_COLOR_F kCurve = {1.00f, 0.62f, 0.22f, 1.0f};
const D2D1_COLOR_F kLinear = {0.55f, 0.58f, 0.70f, 0.8f};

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
    {kParamMix, Madoi::tr (L"Mix", L"Mix"), 0.0},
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
	l.top = 54.0f;
	l.bottom = std::max (l.top + 40.0f, l.ctrlTop - 24.0f);
	l.curveLeft = 24.0f;
	l.curveRight = l.curveLeft + (l.bottom - l.top);
	l.left = l.curveRight + 64.0f;
	l.right = std::max (l.left + 40.0f, l.panelLeft - 32.0f);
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
	Point p;
	p.dt = static_cast<float> (std::min (dt, 0.5));
	float squash = 0.0f;
	if (s)
	{
		const float in = s->extra[kExtraIn].take ();
		const float out = s->extra[kExtraOut].take ();
		const float comp = s->extra[kExtraComp].take ();
		squash = s->extra[kExtraSquash].take ();
		// 音が来ていない(処理が止まっている)フレームは前の値
		if (in > 0.0f)
			lastIn_ = in - kOffset;
		if (out > 0.0f)
			lastOut_ = out - kOffset;
		if (comp > 0.0f)
			compDb_ = comp - kOffset;
	}
	p.inDb = lastIn_;
	p.outDb = lastOut_;
	// 削れた量: 上がるときはすぐ、戻るときは 1 秒で 6dB
	squashDb_ = std::max (squash, squashDb_ - static_cast<float> (6.0 * dt));
	// 曲線の図の印: 入力の RMS から(ピークは RMS の約 +10dB とみる)。戻りはゆっくり
	const float pk = lastIn_ > -150.0f ? std::min (1.0f, std::pow (10.0f, (lastIn_ + 10.0f) / 20.0f)) : 0.0f;
	peakIn_ = std::max (pk, peakIn_ - static_cast<float> (0.5 * dt));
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
		drawCurve (l);
		drawMap (l);
		drawControls (l);
	}
	panel_.draw (*this, controller_ ? controller_->outputGainDb () : 0.0);
}

void EditorView::drawCurve (const Layout& l)
{
	const D2D1_RECT_F r = D2D1::RectF (l.curveLeft, l.top, l.curveRight, l.bottom);
	fillRect (r, Theme::PlotBottom);
	const float cx = (r.left + r.right) * 0.5f, cy = (r.top + r.bottom) * 0.5f;
	const float hw = (r.right - r.left) * 0.5f, hh = (r.bottom - r.top) * 0.5f;
	auto px = [&] (double x) { return cx + static_cast<float> (x / kCurveRange) * hw; };
	auto py = [&] (double y) { return cy - static_cast<float> (std::clamp (y / kCurveRange, -1.0, 1.0)) * hh; };
	for (double g = -1.0; g <= 1.001; g += 0.5)
	{
		line (px (g), r.top, px (g), r.bottom, g == 0.0 ? Theme::GridMajor : Theme::GridMinor);
		line (r.left, py (g), r.right, py (g), g == 0.0 ? Theme::GridMajor : Theme::GridMinor);
	}
	drawText (Madoi::tr (L"飽和の曲線(横 = 入力、縦 = 出力)", L"Transfer curve (x = in, y = out)"), r.left, r.top - 18.0f,
	          r.right + 40.0f, r.top - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	// そのまま(飽和なし)
	for (int i = 0; i < 20; i += 2)
	{
		const double a = -1.0 + i * 0.1, b = a + 0.1;
		line (px (a), py (a), px (b), py (b), kLinear, 1.0f);
	}
	const double amount = controller_->plain (kParamAmount);
	const double mix = controller_->plain (kParamMix) / 100.0;
	std::vector<D2D1_POINT_2F> pts;
	for (int i = 0; i <= 160; ++i)
	{
		const double x = -kCurveRange + 2.0 * kCurveRange * i / 160.0;
		const double y = (1.0 - mix) * x + mix * Dsp::curve (x, amount);
		pts.push_back (D2D1::Point2F (px (x), py (y)));
	}
	strokePolyline (pts, kCurve, 2.0f);
	// 今の入力の大きさの印
	if (peakIn_ > 0.001f)
	{
		const double y = (1.0 - mix) * peakIn_ + mix * Dsp::curve (peakIn_, amount);
		brush ()->SetColor (kOut);
		rt ()->FillEllipse (D2D1::Ellipse (D2D1::Point2F (px (peakIn_), py (y)), 4.5f, 4.5f), brush ());
	}
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);
}

void EditorView::drawMap (const Layout& l)
{
	const D2D1_RECT_F r = D2D1::RectF (l.left, l.top, l.right, l.bottom);
	fillRect (r, Theme::PlotBottom);
	auto dy = [&] (double db) {
		return r.top + static_cast<float> (std::clamp ((kMapMaxDb - db) / (kMapMaxDb - kMapMinDb), 0.0, 1.0)) * (r.bottom - r.top);
	};
	auto tx = [&] (double ago) { return r.right - static_cast<float> (ago / kSpanSec) * (r.right - r.left); };
	wchar_t buf[200];
	for (int db = 0; db >= kMapMinDb; db -= 12)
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
	drawText (Madoi::tr (L"白 = 入力、桃色 = 出力(補償の後)。重なっていれば音量は同じで音色だけ変わっている",
	                     L"white = input, pink = output (after compensation). Overlapping = same loudness, only tone changes"),
	          r.left, r.top - 18.0f, r.right, r.top - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	double ago = 0.0;
	std::vector<D2D1_POINT_2F> in, out;
	for (int i = 1; i <= kHist && ago <= kSpanSec; ++i)
	{
		const Point& p = hist_[(histPos_ - i + kHist) % kHist];
		ago += p.dt;
		if (p.dt <= 0.0f)
			break;
		const float x = tx (ago - p.dt);
		if (p.inDb > -190.0f)
			in.push_back (D2D1::Point2F (x, dy (p.inDb)));
		if (p.outDb > -190.0f)
			out.push_back (D2D1::Point2F (x, dy (p.outDb)));
	}
	if (in.size () >= 2)
		strokePolyline (in, kIn, 1.4f);
	if (out.size () >= 2)
		strokePolyline (out, kOut, 1.4f);
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);

	if (lastIn_ > -150.0f && lastOut_ > -150.0f)
	{
		swprintf (buf, 200, Madoi::tr (L"入力 %.1f dB   出力 %.1f dB(差 %+.1f dB)", L"In %.1f dB   Out %.1f dB (diff %+.1f dB)"),
		          lastIn_, lastOut_, lastOut_ - lastIn_);
		drawText (buf, r.right - 420.0f, r.top + 4.0f, r.right - 8.0f, r.top + 20.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::Label);
	}
}

void EditorView::drawControls (const Layout& l)
{
	fillRect (D2D1::RectF (0.0f, l.ctrlTop, l.panelLeft, l.height), Theme::PanelBackground);
	line (0.0f, l.ctrlTop, l.panelLeft, l.ctrlTop, Theme::GridMajor);
	const float cy = l.ctrlTop + 58.0f;
	const float kx = 56.0f;
	for (int i = 0; i < kKnobs; ++i)
	{
		knobs_[i].setCenter (kx - 10.0f + i * kKnobSpacing, cy);
		knobs_[i].draw (*this, controller_, Theme::Accent);
	}
	const float x0 = kx - 10.0f + kKnobs * kKnobSpacing - 8.0f;
	wchar_t buf[160];
	swprintf (buf, 160, Madoi::tr (L"自動ゲイン補償 %+.1f dB", L"Auto gain %+.1f dB"), compDb_);
	drawText (buf, x0, l.ctrlTop + 22.0f, x0 + 320.0f, l.ctrlTop + 40.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	          Theme::Label);
	swprintf (buf, 160, Madoi::tr (L"飽和で丸まったピーク %.1f dB", L"Peak rounded by saturation %.1f dB"), squashDb_);
	drawText (buf, x0, l.ctrlTop + 44.0f, x0 + 320.0f, l.ctrlTop + 62.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	          Theme::Label);
	swprintf (buf, 160, Madoi::tr (L"遅延 %d サンプル(4 倍オーバーサンプリング)", L"Latency %d samples (4x oversampling)"),
	          Dsp::kLatency);
	drawText (buf, x0, l.ctrlTop + 66.0f, x0 + 360.0f, l.ctrlTop + 84.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	          Theme::LabelDim);
	drawText (Madoi::tr (L"おすすめの位置: DeEsser・Comp の後、Reverb の前", L"Suggested position: after DeEsser / Comp, before Reverb"),
	          x0, l.ctrlTop + 86.0f, l.panelLeft - 16.0f, l.ctrlTop + 104.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiSaturator プリセット (*.msat)\0*.msat\0", L"MadoiSaturator preset (*.msat)\0*.msat\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"msat";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiSaturator", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiSaturator", MB_OK | MB_ICONWARNING);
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

} // namespace Saturator
