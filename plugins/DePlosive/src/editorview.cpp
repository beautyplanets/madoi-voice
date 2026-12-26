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

namespace DePlosive {

namespace {
constexpr float kKnobSpacing = 84.0f;
constexpr double kMapMinDb = -90.0, kMapMaxDb = 0.0;
constexpr double kLampHoldSec = 0.25; // 短い検出でもランプが見えるように
const D2D1_COLOR_F kDetectBg = {1.00f, 0.42f, 0.72f, 0.30f};
const D2D1_COLOR_F kReduceFill = {1.00f, 0.42f, 0.72f, 0.75f};
const D2D1_COLOR_F kLow = {1.00f, 0.62f, 0.22f, 1.0f};
const D2D1_COLOR_F kMid = {0.92f, 0.94f, 0.98f, 1.0f};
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
    {kParamStrength, Madoi::tr (L"強さ", L"Strength"), 0.0},
    {kParamSens, Madoi::tr (L"敏感さ", L"Sensitivity"), 0.0},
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
		p.reduceDb = s->extra[kExtraReduce].take ();
		p.detect = s->extra[kExtraDetect].take () >= 0.5f;
		const float lo = s->extra[kExtraLow].take ();
		const float mi = s->extra[kExtraMid].take ();
		const float th = s->extra[kExtraThresh].take ();
		// 音が来ていない(処理が止まっている)フレームは前の値
		if (lo > 0.0f)
			lastLow_ = lo - kOffset;
		if (mi > 0.0f)
			lastMid_ = mi - kOffset;
		if (th > 0.0f)
			lastThresh_ = th - kOffset;
	}
	p.lowDb = lastLow_;
	p.midDb = lastMid_;
	p.threshDb = lastThresh_;
	if (p.detect && !prevDetect_)
		++count_;
	prevDetect_ = p.detect;
	lampHold_ = p.detect ? kLampHoldSec : std::max (0.0, lampHold_ - dt);
	// メーター: 上がるときはすぐ、戻るときは 1 秒で 30dB
	meterDb_ = std::max (p.reduceDb, meterDb_ - static_cast<float> (30.0 * dt));
	if (p.reduceDb >= peakDb_)
	{
		peakDb_ = p.reduceDb;
		peakHold_ = 1.5;
	}
	else if ((peakHold_ -= dt) <= 0.0)
		peakDb_ = std::max (0.0f, peakDb_ - static_cast<float> (10.0 * dt));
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
	drawText (Madoi::tr (L"橙 = 低域(20〜120Hz)、白 = 声の帯域(300Hz〜3kHz)、黄色 = 発動のしきい値、桃色 = 検出中・上からの帯は下げた量",
	                     L"orange = low band (20-120 Hz), white = voice band (300 Hz-3 kHz), yellow = trigger threshold, pink = detecting / band from top = reduction"),
	          r.left, r.top - 18.0f, r.right, r.top - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	const float reduceSpan = (r.bottom - r.top) * 0.30f; // 18dB でこの高さ
	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	double ago = 0.0;
	std::vector<D2D1_POINT_2F> low, mid, th;
	for (int i = 1; i <= kHist && ago <= kSpanSec; ++i)
	{
		const Point& p = hist_[(histPos_ - i + kHist) % kHist];
		const double a0 = ago;
		ago += p.dt;
		if (p.dt <= 0.0f)
			break;
		const float x0 = tx (ago), x1 = tx (a0);
		if (p.detect)
			fillRect (D2D1::RectF (x0, r.top, x1 + 0.5f, r.bottom), kDetectBg);
		if (p.reduceDb > 0.05f)
			fillRect (D2D1::RectF (x0, r.top, x1 + 0.5f, r.top + reduceSpan * static_cast<float> (p.reduceDb / kMaxReductionDb)),
			          kReduceFill);
		if (p.lowDb > -190.0f)
			low.push_back (D2D1::Point2F (x1, dy (p.lowDb)));
		if (p.midDb > -190.0f)
			mid.push_back (D2D1::Point2F (x1, dy (p.midDb)));
		if (p.threshDb > -190.0f)
			th.push_back (D2D1::Point2F (x1, dy (p.threshDb)));
	}
	if (th.size () >= 2)
		strokePolyline (th, kThresh, 1.2f);
	if (mid.size () >= 2)
		strokePolyline (mid, kMid, 1.2f);
	if (low.size () >= 2)
		strokePolyline (low, kLow, 1.6f);
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);

	swprintf (buf, 200, Madoi::tr (L"検出した回数 %d", L"Detections %d"), count_);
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
	drawButton (*this, b, Madoi::tr (L"検出する低域だけを聞く", L"Detector listen"),
	            controller_->getParamNormalized (kParamListen) >= 0.5);
	drawText (Madoi::tr (L"遅延 8ms(先読みのため)", L"Latency 8 ms (look-ahead)"), b.left, b.bottom + 6.0f, b.right + 40.0f,
	          b.bottom + 22.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	// 検出中ランプ
	const float lx = b.right + 34.0f, ly = l.ctrlTop + 20.0f;
	const bool lit = lampHold_ > 0.0;
	brush ()->SetColor (lit ? kLampOn : kLampOff);
	rt ()->FillEllipse (D2D1::Ellipse (D2D1::Point2F (lx, ly), 9.0f, 9.0f), brush ());
	brush ()->SetColor (Theme::ButtonEdge);
	rt ()->DrawEllipse (D2D1::Ellipse (D2D1::Point2F (lx, ly), 9.0f, 9.0f), brush (), 1.0f);
	drawText (Madoi::tr (L"検出中", L"Detecting"), lx + 16.0f, ly - 8.0f, lx + 120.0f, ly + 8.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, lit ? Theme::Label : Theme::LabelDim);

	// 減衰量メーター(0〜18dB、右へ伸びる)
	const float mx0 = lx - 9.0f, mx1 = std::max (mx0 + 80.0f, l.panelLeft - 24.0f);
	const float my0 = l.ctrlTop + 58.0f, my1 = my0 + 12.0f;
	fillRect (D2D1::RectF (mx0, my0, mx1, my1), Theme::PlotBottom);
	const float w = mx1 - mx0;
	fillRect (D2D1::RectF (mx0, my0, mx0 + w * std::clamp (meterDb_ / static_cast<float> (kMaxReductionDb), 0.0f, 1.0f), my1),
	          kReduceFill);
	const float px = mx0 + w * std::clamp (peakDb_ / static_cast<float> (kMaxReductionDb), 0.0f, 1.0f);
	if (peakDb_ > 0.05f)
		line (px, my0 - 2.0f, px, my1 + 2.0f, Theme::Label, 1.5f);
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (D2D1::RectF (mx0, my0, mx1, my1), brush (), 1.0f);
	wchar_t buf[120];
	for (int db = 0; db <= 18; db += 6)
	{
		const float x = mx0 + w * db / 18.0f;
		swprintf (buf, 120, L"%d", db);
		drawText (buf, x - 14.0f, my1 + 2.0f, x + 14.0f, my1 + 16.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
		          Theme::LabelDim);
	}
	swprintf (buf, 120, Madoi::tr (L"減衰量 -%.1f dB(最大 -%.1f)", L"Reduction -%.1f dB (peak -%.1f)"), meterDb_, peakDb_);
	drawText (buf, mx0, my0 - 20.0f, mx1, my0 - 4.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::Label);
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiDePlosive プリセット (*.mdps)\0*.mdps\0", L"MadoiDePlosive preset (*.mdps)\0*.mdps\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mdps";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiDePlosive", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiDePlosive", MB_OK | MB_ICONWARNING);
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

} // namespace DePlosive
