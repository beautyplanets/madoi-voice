// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "editorview.h"

#include "duckingui.h"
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

namespace Delay {

namespace {
constexpr float kKnobSpacing = 76.0f;
constexpr double kMapMinDb = -60.0;
const D2D1_COLOR_F kCenter = {0.80f, 0.84f, 0.93f, 1.0f};
const D2D1_COLOR_F kLeft = {0.38f, 0.94f, 0.92f, 1.0f};
const D2D1_COLOR_F kRight = {1.00f, 0.42f, 0.72f, 1.0f};
const D2D1_COLOR_F kDim = {0.45f, 0.48f, 0.55f, 1.0f};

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
    {kParamTime, Madoi::tr (L"時間", L"Time"), 0.0},        {kParamBpm, Madoi::tr (L"テンポ", L"Tempo"), 0.0},       {kParamFeedback, Madoi::tr (L"繰り返し", L"Feedback"), 0.0},
    {kParamMix, Madoi::tr (L"エコーの大きさ", L"Echo level"), 0.0}, {kParamWidth, Madoi::tr (L"広がり", L"Width"), 0.0},     {kParamLowCut, Madoi::tr (L"低域カット", L"Low cut"), 0.0},
    {kParamHighCut, Madoi::tr (L"高域カット", L"High cut"), 1.0}, {kParamWobble, Madoi::tr (L"揺れ", L"Wobble"), 0.0},
    // ここから下はダッキングの段(Reverb と共通の見た目)
    {kParamDuckAmount, Madoi::tr (L"量", L"Amount"), 0.0},      {kParamDuckSens, Madoi::tr (L"敏感さ", L"Sensitivity"), 0.0}, {kParamDuckRelease, Madoi::tr (L"戻り", L"Release"), 0.0},
};
const wchar_t* const kNoteLabels[kNumNotes] = {L"ms", L"1/2", L"1/4.", L"1/4", L"1/8.", L"1/4T", L"1/8", L"1/16"};

// 図の横の範囲(秒)。エコーが -60dB まで落ちる時間に合わせて、きりのいい値にする
double mapSpanSec (double delayMs, double fb)
{
	const double repeats = fb > 0.001 ? std::min (40.0, 60.0 / (-20.0 * std::log10 (fb)) + 1.0) : 1.0;
	const double need = delayMs * 0.001 * (repeats + 0.5);
	for (double s : {0.5, 1.0, 2.0, 3.0, 5.0, 8.0, 12.0, 20.0, 30.0})
		if (need <= s)
			return s;
	return 30.0;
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
	l.ctrlTop = l.height - 112.0f - kDuckStripHeight; // いちばん下はダッキングの段
	l.left = 56.0f;
	l.right = std::max (l.left + 40.0f, l.panelLeft - 32.0f);
	l.top = 54.0f;
	l.bottom = std::max (l.top + 40.0f, l.ctrlTop - 24.0f);
	panel_.setBounds (l.panelLeft, l.width, 32.0f, l.height - 28.0f, l.height);
	return l;
}

D2D1_RECT_F EditorView::noteButton (const Layout& l, int i) const
{
	const float x = l.left + kMainKnobs * kKnobSpacing - 16.0f + (i % 4) * 44.0f;
	const float y = l.ctrlTop + 28.0f + (i / 4) * 30.0f;
	return D2D1::RectF (x, y, x + 40.0f, y + 24.0f);
}

D2D1_RECT_F EditorView::pingPongButton (const Layout& l) const
{
	const float x = l.left + kMainKnobs * kKnobSpacing - 16.0f + 4 * 44.0f + 8.0f;
	const float y = l.ctrlTop + 28.0f;
	return D2D1::RectF (x, y, x + 84.0f, y + 54.0f);
}

double EditorView::currentDelayMs () const
{
	return delayMsOf (controller_->plain (kParamTime), roundIndex (controller_->plain (kParamNote), kNumNotes),
	                  controller_->plain (kParamBpm));
}

//------------------------------------------------------------------------------
// 毎フレームの更新
//------------------------------------------------------------------------------
void EditorView::onFrame (double dt)
{
	computeLayout ();
	SharedState* s = controller_ ? controller_->shared () : nullptr;
	panel_.update (dt, s, controller_ && controller_->clipAutoClear ());
	float duck = 0.0f;
	if (s)
	{
		duck = s->extra[kExtraDuck].take ();
		singing_ = s->extra[kExtraSinging].take () >= 0.5f;
		const float w = s->extra[kExtraWet].take ();
		wetDb_ = w > 0.0f ? w - kOffset : -200.0f;
	}
	// 下げるときはすぐ、戻すときはゆっくり(読みやすいように)
	const float k = duck > duckDb_ ? 1.0f : static_cast<float> (std::min (1.0, dt * 8.0));
	duckDb_ += (duck - duckDb_) * k;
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
	const double delayMs = currentDelayMs ();
	const double fb = controller_->plain (kParamFeedback) * 0.01;
	const double mix = controller_->plain (kParamMix);
	const bool pingPong = controller_->getParamNormalized (kParamPingPong) >= 0.5;
	const bool bypass = controller_->getParamNormalized (kParamBypass) >= 0.5;
	const double span = mapSpanSec (delayMs, fb);
	auto tx = [&] (double sec) { return r.left + static_cast<float> (sec / span) * (r.right - r.left); };
	auto dy = [&] (double db) {
		return r.top + static_cast<float> (std::clamp (db / kMapMinDb, 0.0, 1.0)) * (r.bottom - r.top);
	};

	wchar_t buf[160];
	for (int db = 0; db >= kMapMinDb; db -= 12)
	{
		const float y = dy (db);
		line (r.left, y, r.right, y, db == 0 ? Theme::GridMajor : Theme::GridMinor);
		swprintf (buf, 160, L"%d dB", db);
		drawText (buf, r.left - 54.0f, y - 8.0f, r.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::LabelDim);
	}
	const double step = span <= 1.0 ? 0.1 : (span <= 3.0 ? 0.5 : (span <= 12.0 ? 1.0 : 5.0));
	for (double t = 0.0; t <= span + 1e-9; t += step)
	{
		const float x = tx (t);
		line (x, r.top, x, r.bottom, t == 0.0 ? Theme::GridMajor : Theme::GridMinor);
		if (step < 1.0)
			swprintf (buf, 160, Madoi::tr (L"%.1f 秒", L"%.1f s"), t);
		else
			swprintf (buf, 160, Madoi::tr (L"%.0f 秒", L"%.0f s"), t);
		drawText (buf, x - 30.0f, r.bottom + 2.0f, x + 30.0f, r.bottom + 18.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	}
	swprintf (buf, 160, Madoi::tr (L"エコー(横 = 時間、縦 = 大きさ)  間隔 %.0f ms%ls", L"Echoes (x = time, y = level)  interval %.0f ms%ls"), delayMs,
	          pingPong ? Madoi::tr (L"  水色 = 左、桃色 = 右", L"  cyan = left, pink = right") : L"");
	drawText (buf, r.left, r.top - 18.0f, r.right, r.top - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	          Theme::LabelDim);

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	// 元の声
	fillRect (D2D1::RectF (tx (0.0), dy (0.0), tx (0.0) + 4.0f, r.bottom), kCenter);
	const float barW = std::clamp (static_cast<float> (delayMs * 0.001 / span) * (r.right - r.left) * 0.35f, 2.0f, 14.0f);
	const double fbDb = fb > 1e-4 ? 20.0 * std::log10 (fb) : -200.0;
	for (int n = 1; n <= 200; ++n)
	{
		const double t = delayMs * 0.001 * n;
		if (t > span)
			break;
		const double db = mix + (n - 1) * fbDb;
		if (db < kMapMinDb)
			break;
		D2D1_COLOR_F col = pingPong ? (n % 2 ? kLeft : kRight) : kCenter;
		if (bypass)
			col = kDim;
		const float x = tx (t);
		if (duckDb_ > 0.05f && !bypass)
		{
			// 下げている分は薄く
			D2D1_COLOR_F ghost = col;
			ghost.a = 0.25f;
			fillRect (D2D1::RectF (x - barW * 0.5f, dy (db), x + barW * 0.5f, r.bottom), ghost);
			fillRect (D2D1::RectF (x - barW * 0.5f, dy (db - duckDb_), x + barW * 0.5f, r.bottom), col);
		}
		else
			fillRect (D2D1::RectF (x - barW * 0.5f, dy (db), x + barW * 0.5f, r.bottom), col);
	}
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);

	// 右上: 今の状態
	if (wetDb_ > -120.0f)
		swprintf (buf, 160, Madoi::tr (L"エコーの出力 %.1f dB   ダッキング -%.1f dB", L"Echo out %.1f dB   ducking -%.1f dB"), wetDb_, duckDb_);
	else
		swprintf (buf, 160, Madoi::tr (L"ダッキング -%.1f dB", L"Ducking -%.1f dB"), duckDb_);
	drawText (buf, r.right - 360.0f, r.top + 4.0f, r.right - 8.0f, r.top + 20.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::Label);
}

void EditorView::drawControls (const Layout& l)
{
	fillRect (D2D1::RectF (0.0f, l.ctrlTop, l.panelLeft, l.height), Theme::PanelBackground);
	line (0.0f, l.ctrlTop, l.panelLeft, l.ctrlTop, Theme::GridMajor);
	const float cy = l.ctrlTop + 58.0f;
	const int note = roundIndex (controller_->plain (kParamNote), kNumNotes);
	// ダッキングの段
	{
		Madoi::ParamKnob* dk[3] = {&knobs_[kMainKnobs], &knobs_[kMainKnobs + 1], &knobs_[kMainKnobs + 2]};
		drawDuckingStrip (*this, D2D1::RectF (0.0f, l.height - kDuckStripHeight, l.panelLeft, l.height), dk, controller_, duckDb_,
		                  singing_, controller_->plain (kParamDuckAmount) > 0.05);
	}
	for (int i = 0; i < kMainKnobs; ++i)
	{
		knobs_[i].setCenter (l.left - 10.0f + i * kKnobSpacing, cy);
		// 音符で決めているときは「時間」、ms で決めているときは「テンポ」を使わない
		const bool unused = (kKnobDefs[i].id == kParamTime && note != kNoteMs) ||
		                    (kKnobDefs[i].id == kParamBpm && note == kNoteMs);
		knobs_[i].draw (*this, controller_, unused ? kDim : Theme::Accent);
	}
	// フィルタの端は「オフ」
	const struct
	{
		int knob;
		bool off;
	} offs[] = {{5, controller_->plain (kParamLowCut) <= kLowCutOff},
	            {6, controller_->plain (kParamHighCut) >= kHighCutOff}};
	for (const auto& o : offs)
		if (o.off)
		{
			const D2D1_POINT_2F c = knobs_[o.knob].center ();
			const float y = c.y + ParamKnob::kRadius + 7.0f;
			fillRect (D2D1::RectF (c.x - 36.0f, y, c.x + 36.0f, y + 18.0f), Theme::PanelBackground);
			drawText (Madoi::tr (L"オフ", L"Off"), c.x - 36.0f, y, c.x + 36.0f, y + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
			          Theme::Label);
		}
	const D2D1_RECT_F b0 = noteButton (l, 0);
	wchar_t buf[96];
	if (note == kNoteMs)
		swprintf (buf, 96, Madoi::tr (L"間隔の決め方", L"Interval"));
	else
		swprintf (buf, 96, Madoi::tr (L"間隔の決め方(= %.0f ms)", L"Interval (= %.0f ms)"), currentDelayMs ());
	drawText (buf, b0.left, l.ctrlTop + 8.0f, b0.left + 200.0f, l.ctrlTop + 24.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	for (int i = 0; i < kNumNotes; ++i)
		drawButton (*this, noteButton (l, i), kNoteLabels[i], note == i);
	drawButton (*this, pingPongButton (l), Madoi::tr (L"ピンポン", L"Ping-pong"),
	            controller_->getParamNormalized (kParamPingPong) >= 0.5);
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiDelay プリセット (*.mdly)\0*.mdly\0", L"MadoiDelay preset (*.mdly)\0*.mdly\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mdly";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiDelay", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiDelay", MB_OK | MB_ICONWARNING);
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
			for (int i = 0; i < kNumNotes; ++i)
				if (inRect (noteButton (l, i), mouseX_, mouseY_))
				{
					controller_->setPlain (kParamNote, i);
					return 0;
				}
			if (inRect (pingPongButton (l), mouseX_, mouseY_))
			{
				const bool on = controller_->getParamNormalized (kParamPingPong) >= 0.5;
				editParam (controller_, kParamPingPong, on ? 0.0 : 1.0);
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
				for (int i = 0; i < kNumNotes; ++i)
					if (inRect (noteButton (l, i), mouseX_, mouseY_))
						id = IDC_HAND;
				if (inRect (pingPongButton (l), mouseX_, mouseY_))
					id = IDC_HAND;
				SetCursor (LoadCursorW (nullptr, id));
				return TRUE;
			}
			break;
		default: break;
	}
	return D2DView::handleMessage (msg, wp, lp);
}

} // namespace Delay
