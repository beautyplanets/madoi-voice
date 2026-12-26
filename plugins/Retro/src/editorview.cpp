// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "editorview.h"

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
#include "lang.h"

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Madoi;

namespace Retro {

namespace {
constexpr float kKnobSpacing = 84.0f;
constexpr double kMinHz = 20.0, kMaxHz = 20000.0;
constexpr double kTopDb = 15.0, kBottomDb = -15.0;
constexpr double kGraphSr = 48000.0;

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
    {kParamBass, Madoi::tr (L"低音", L"Bass"), 0.0},          {kParamBassFreq, Madoi::tr (L"低音の周波数", L"Bass freq"), 0.0},
    {kParamHarsh, Madoi::tr (L"耳あたり", L"Harshness"), 2.0 / 3.0}, {kParamHarshFreq, Madoi::tr (L"耳あたりの周波数", L"Harshness freq"), 0.0},
    {kParamWarmth, Madoi::tr (L"温かみ", L"Warmth"), 0.0},      {kParamSoft, Madoi::tr (L"やわらかさ", L"Softness"), 1.0},
    {kParamWidth, Madoi::tr (L"広がり", L"Width"), 0.0},       {kParamMix, Madoi::tr (L"ミックス", L"Mix"), 0.0},
};
const D2D1_COLOR_F kHandleColor[3] = {Theme::SpecLine, Theme::CurveLine, Theme::Response};
const wchar_t* kHandleName[3] = {Madoi::tr (L"低音", L"Bass"), Madoi::tr (L"耳あたり", L"Harshness"), Madoi::tr (L"やわらかさ", L"Softness")};

Params paramsOf (Controller* c)
{
	Params p;
	p.bass = c->plain (kParamBass);
	p.bassFreq = c->plain (kParamBassFreq);
	p.harsh = c->plain (kParamHarsh);
	p.harshFreq = c->plain (kParamHarshFreq);
	p.warmth = c->plain (kParamWarmth);
	p.soft = c->plain (kParamSoft);
	p.width = c->plain (kParamWidth);
	p.mix = c->plain (kParamMix);
	return p;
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
	l.left = 44.0f;
	l.top = 40.0f;
	l.right = std::max (l.left + 40.0f, l.panelLeft - 16.0f);
	l.ctrlTop = l.height - 112.0f;
	l.bottom = std::max (l.top + 40.0f, l.ctrlTop - 26.0f);
	panel_.setBounds (l.panelLeft, l.width, 32.0f, l.height - 28.0f, l.height);
	return l;
}

float EditorView::freqToX (const Layout& l, double hz) const
{
	const double t = std::log (std::clamp (hz, kMinHz, kMaxHz) / kMinHz) / std::log (kMaxHz / kMinHz);
	return l.left + static_cast<float> (t) * (l.right - l.left);
}

double EditorView::xToFreq (const Layout& l, float x) const
{
	const double t = std::clamp ((x - l.left) / (l.right - l.left), 0.0f, 1.0f);
	return kMinHz * std::pow (kMaxHz / kMinHz, t);
}

float EditorView::dbToY (const Layout& l, double db) const
{
	const double t = (kTopDb - std::clamp (db, kBottomDb, kTopDb)) / (kTopDb - kBottomDb);
	return l.top + static_cast<float> (t) * (l.bottom - l.top);
}

double EditorView::yToDb (const Layout& l, float y) const
{
	return kTopDb - (y - l.top) / (l.bottom - l.top) * (kTopDb - kBottomDb);
}

D2D1_POINT_2F EditorView::handlePos (const Layout& l, int h)
{
	if (h == kHandleBass)
		return D2D1::Point2F (freqToX (l, controller_->plain (kParamBassFreq)), dbToY (l, controller_->plain (kParamBass)));
	if (h == kHandleHarsh)
		return D2D1::Point2F (freqToX (l, controller_->plain (kParamHarshFreq)), dbToY (l, controller_->plain (kParamHarsh)));
	// やわらかさ: カットオフ周波数での曲線の高さ
	const double hz = controller_->plain (kParamSoft);
	return D2D1::Point2F (freqToX (l, hz), dbToY (l, toneResponseDb (paramsOf (controller_), hz, kGraphSr)));
}

void EditorView::onFrame (double dt)
{
	computeLayout ();
	panel_.update (dt, controller_ ? controller_->shared () : nullptr, controller_ && controller_->clipAutoClear ());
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
	wchar_t buf[64];
	const double freqs[] = {50, 100, 200, 500, 1000, 2000, 5000, 10000};
	for (double f : freqs)
	{
		const float x = freqToX (l, f);
		line (x, l.top, x, l.bottom, Theme::GridMinor);
		if (f >= 1000)
			swprintf (buf, 64, L"%gk", f / 1000);
		else
			swprintf (buf, 64, L"%g", f);
		drawText (buf, x - 20.0f, l.bottom + 3.0f, x + 20.0f, l.bottom + 19.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	}
	for (int db = 15; db >= -15; db -= 5)
	{
		const float y = dbToY (l, db);
		line (l.left, y, l.right, y, db == 0 ? Theme::ZeroLine : Theme::GridMinor);
		swprintf (buf, 64, L"%+d", db);
		drawText (db == 0 ? L"0" : buf, 0.0f, y - 8.0f, l.left - 6.0f, y + 8.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::LabelDim);
	}

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	const Params p = paramsOf (controller_);
	std::vector<D2D1_POINT_2F> pts;
	for (float x = l.left; x <= l.right; x += 2.0f)
		pts.push_back (D2D1::Point2F (x, dbToY (l, toneResponseDb (p, xToFreq (l, x), kGraphSr))));
	strokePolyline (pts, Theme::Accent, 2.0f);
	for (int h = 0; h < kHandles; ++h)
	{
		const D2D1_POINT_2F c = handlePos (l, h);
		const bool hot = drag_ == h;
		if (h == kHandleSoft && p.soft >= kSoftOff)
			continue;
		brush ()->SetColor (hot ? Theme::PointHot : kHandleColor[h]);
		rt ()->FillEllipse (D2D1::Ellipse (c, 6.0f, 6.0f), brush ());
		drawText (kHandleName[h], c.x - 50.0f, c.y - 26.0f, c.x + 50.0f, c.y - 10.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_CENTER, hot ? Theme::PointHot : kHandleColor[h]);
	}
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);

	drawText (Madoi::tr (L"音色(低音・耳あたり・やわらかさ)。点をドラッグ。温かみと広がりはグラフに出ない", L"Tone (bass, harshness, softness). Drag the points. Warmth and width are not shown in the graph"), l.left + 330.0f, 8.0f,
	          l.right, 28.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::LabelDim);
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
	if (controller_->plain (kParamSoft) >= kSoftOff)
	{
		const D2D1_POINT_2F c = knobs_[5].center ();
		const float y = c.y + ParamKnob::kRadius + 7.0f;
		fillRect (D2D1::RectF (c.x - 40.0f, y, c.x + 40.0f, y + 18.0f), Theme::PanelBackground);
		drawText (Madoi::tr (L"オフ", L"Off"), c.x - 40.0f, y, c.x + 40.0f, y + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
		          Theme::Label);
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiRetro プリセット (*.mrtr)\0*.mrtr\0", L"MadoiRetro preset (*.mrtr)\0*.mrtr\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mrtr";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiRetro", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiRetro", MB_OK | MB_ICONWARNING);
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

int EditorView::handleAt (const Layout& l, float x, float y)
{
	if (!controller_)
		return kNone;
	int best = kNone;
	float bestD = 10.0f * 10.0f;
	for (int h = 0; h < kHandles; ++h)
	{
		if (h == kHandleSoft && controller_->plain (kParamSoft) >= kSoftOff)
			continue;
		const D2D1_POINT_2F c = handlePos (l, h);
		const float d = (x - c.x) * (x - c.x) + (y - c.y) * (y - c.y);
		if (d <= bestD)
		{
			bestD = d;
			best = h;
		}
	}
	return best;
}

void EditorView::beginHandle (int h)
{
	drag_ = h;
	if (h == kHandleBass)
	{
		controller_->beginEdit (kParamBass);
		controller_->beginEdit (kParamBassFreq);
	}
	else if (h == kHandleHarsh)
	{
		controller_->beginEdit (kParamHarsh);
		controller_->beginEdit (kParamHarshFreq);
	}
	else
		controller_->beginEdit (kParamSoft);
}

void EditorView::endHandle ()
{
	if (drag_ == kNone || !controller_)
	{
		drag_ = kNone;
		return;
	}
	if (drag_ == kHandleBass)
	{
		controller_->endEdit (kParamBass);
		controller_->endEdit (kParamBassFreq);
	}
	else if (drag_ == kHandleHarsh)
	{
		controller_->endEdit (kParamHarsh);
		controller_->endEdit (kParamHarshFreq);
	}
	else
		controller_->endEdit (kParamSoft);
	drag_ = kNone;
}

void EditorView::dragHandle (const Layout& l)
{
	auto set = [this] (ParamID id, double v) {
		const double n = specOf (id).toNormalized (specOf (id).clamp (v));
		controller_->setParamNormalized (id, n);
		controller_->performEdit (id, n);
	};
	const double hz = xToFreq (l, mouseX_);
	const double db = std::round (yToDb (l, mouseY_) * 10.0) / 10.0;
	if (drag_ == kHandleBass)
	{
		set (kParamBassFreq, hz);
		set (kParamBass, db);
	}
	else if (drag_ == kHandleHarsh)
	{
		set (kParamHarshFreq, hz);
		set (kParamHarsh, db);
	}
	else if (drag_ == kHandleSoft)
		set (kParamSoft, std::min (hz, kSoftOff - 1.0)); // ドラッグではオフにしない(ノブを右端でオフ)
}

void EditorView::cancelDrags ()
{
	for (auto& k : knobs_)
		k.cancelDrag (controller_);
	panel_.cancelDrag (controller_);
	endHandle ();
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
			const Layout l = computeLayout ();
			const bool shift = (wp & MK_SHIFT) != 0;
			if (panel_.knobDragging ())
				panel_.mouseMove (mouseY_, shift, controller_);
			else if (ParamKnob* k = draggingKnob ())
				k->mouseMove (mouseY_, shift, controller_);
			else if (drag_ != kNone && controller_)
				dragHandle (l);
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
			if (ParamKnob* k = knobAt (mouseX_, mouseY_))
			{
				if (k->mouseDown (mouseX_, mouseY_, controller_))
					SetCapture (hwnd_);
				return 0;
			}
			const int h = handleAt (l, mouseX_, mouseY_);
			if (h != kNone)
			{
				beginHandle (h);
				SetCapture (hwnd_);
			}
			return 0;
		}
		case WM_LBUTTONUP:
		{
			bool handled = panel_.mouseUp (controller_);
			if (ParamKnob* k = draggingKnob ())
				handled = k->mouseUp (controller_);
			if (drag_ != kNone)
			{
				endHandle ();
				handled = true;
			}
			if (handled && GetCapture () == hwnd_)
				ReleaseCapture ();
			return 0;
		}
		case WM_CAPTURECHANGED:
			cancelDrags ();
			return 0;
		case WM_LBUTTONDBLCLK:
		{
			const Layout l = computeLayout ();
			if (!controller_)
				return 0;
			if (panel_.doubleClick (mouseX_, mouseY_, controller_))
				return 0;
			if (ParamKnob* k = knobAt (mouseX_, mouseY_))
				k->doubleClick (mouseX_, mouseY_, controller_);
			else if (const int h = handleAt (l, mouseX_, mouseY_); h == kHandleBass)
				controller_->setPlain (kParamBass, kSpecBass.def);
			else if (h == kHandleHarsh)
				controller_->setPlain (kParamHarsh, kSpecHarsh.def);
			else if (h == kHandleSoft)
				controller_->setPlain (kParamSoft, kSpecSoft.def);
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
				else if (drag_ != kNone || handleAt (l, mouseX_, mouseY_) != kNone)
					id = IDC_SIZEALL;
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

} // namespace Retro
