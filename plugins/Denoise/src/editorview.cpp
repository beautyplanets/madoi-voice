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

namespace Denoise {

namespace {
constexpr float kKnobSpacing = 90.0f;
constexpr double kTopDb = 0.0, kBottomDb = -90.0;
const D2D1_COLOR_F kInFill = {0.62f, 0.58f, 0.88f, 0.30f};
const D2D1_COLOR_F kOutColor = {0.38f, 0.94f, 0.92f, 1.0f};
const D2D1_COLOR_F kRemColor = {1.00f, 0.60f, 0.30f, 0.9f};
const D2D1_COLOR_F kVadColor = {0.30f, 0.90f, 0.55f, 0.75f};
const D2D1_COLOR_F kGateColor = {1.00f, 0.35f, 0.35f, 0.35f};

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
    {kParamReduction, Madoi::tr (L"抑える量", L"Reduction"), 0.0},
    {kParamGateDepth, Madoi::tr (L"無声ゲートの深さ", L"Gate depth"), 0.0},
    {kParamVadThresh, Madoi::tr (L"声とみなす", L"Voice threshold"), 0.0},
    {kParamGateHold, Madoi::tr (L"ゲートの保持", L"Gate hold"), 0.0},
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
	l.infoLeft = l.panelLeft - 170.0f;
	l.ctrlTop = l.height - 130.0f;
	l.left = 46.0f;
	l.right = std::max (l.left + 40.0f, l.infoLeft - 16.0f);
	l.top = 52.0f;
	l.bottom = std::max (l.top + 40.0f, l.ctrlTop - 14.0f);
	panel_.setBounds (l.panelLeft, l.width, 32.0f, l.height - 28.0f, l.height);
	return l;
}

float EditorView::dbToY (float top, float bottom, double db) const
{
	const double t = (kTopDb - std::clamp (db, kBottomDb, kTopDb)) / (kTopDb - kBottomDb);
	return top + static_cast<float> (t) * (bottom - top);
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
		const float in = s->extra[kExtraIn].take (), out = s->extra[kExtraOut].take (), rem = s->extra[kExtraRemoved].take ();
		const float vad = s->extra[kExtraVad].take (), gate = s->extra[kExtraGate].take ();
		const float rate = s->extra[kExtraRate].take ();
		if (rate > 0.0f)
			rate_ = rate;
		if (in > 0.0f || out > 0.0f)
		{
			const double fall = 40.0 * dt;
			inDb_ = std::max<double> (in - kOffset, inDb_ - fall);
			outDb_ = std::max<double> (out - kOffset, outDb_ - fall);
			remDb_ = std::max<double> (rem - kOffset, remDb_ - fall);
			vad_ = vad;
			gate_ = gate;
			accIn_ = std::max (accIn_, in - kOffset);
			accOut_ = std::max (accOut_, out - kOffset);
			accRem_ = std::max (accRem_, rem - kOffset);
			accVad_ = std::max (accVad_, vad);
			accGate_ = std::max (accGate_, gate);
		}
	}
	histAcc_ += std::min (dt, 0.5);
	while (histAcc_ >= 1.0 / 30.0)
	{
		histAcc_ -= 1.0 / 30.0;
		histIn_[histPos_] = accIn_;
		histOut_[histPos_] = accOut_;
		histRem_[histPos_] = accRem_;
		histVad_[histPos_] = accVad_;
		histGate_[histPos_] = accGate_;
		histPos_ = (histPos_ + 1) % kHistory;
		accIn_ = accOut_ = accRem_ = -200.0f;
		accVad_ = accGate_ = 0.0f;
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
	// 上 75% = 大きさ、下 25% = 声らしさ
	const float split = l.top + (l.bottom - l.top) * 0.72f;
	const D2D1_RECT_F r = D2D1::RectF (l.left, l.top, l.right, split - 6.0f);
	const D2D1_RECT_F v = D2D1::RectF (l.left, split + 14.0f, l.right, l.bottom);
	fillRect (r, Theme::PlotBottom);
	fillRect (v, Theme::PlotBottom);
	wchar_t buf[64];
	for (int db = 0; db >= kBottomDb; db -= 15)
	{
		const float y = dbToY (r.top, r.bottom, db);
		line (r.left, y, r.right, y, Theme::GridMinor);
		swprintf (buf, 64, L"%d", db);
		drawText (buf, r.left - 40.0f, y - 8.0f, r.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::LabelDim);
	}
	drawText (Madoi::tr (L"直近 8 秒の大きさ(紫 = 入力、青緑 = 出力、橙 = 取り除いた音)", L"Last 8 s level (purple = input, teal = output, orange = removed)"), r.left, r.top - 18.0f, r.right, r.top - 2.0f,
	          labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	drawText (Madoi::tr (L"声らしさ(緑)と、しきい値(点線)。赤 = ゲートで下げている所", L"Voice probability (green) and threshold (dotted). Red = gated"), v.left, v.top - 16.0f, v.right, v.top,
	          labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	const float w = (r.right - r.left) / kHistory;
	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	std::vector<D2D1_POINT_2F> outPts, remPts;
	for (int i = 0; i < kHistory; ++i)
	{
		const int k = (histPos_ + i) % kHistory;
		const float x0 = r.left + i * w, x1 = x0 + w + 0.5f;
		if (histIn_[k] > kBottomDb)
			fillRect (D2D1::RectF (x0, dbToY (r.top, r.bottom, histIn_[k]), x1, r.bottom), kInFill);
		outPts.push_back (D2D1::Point2F (x0 + 0.5f * w, dbToY (r.top, r.bottom, histOut_[k])));
		remPts.push_back (D2D1::Point2F (x0 + 0.5f * w, dbToY (r.top, r.bottom, histRem_[k])));
	}
	strokePolyline (remPts, kRemColor, 1.0f);
	strokePolyline (outPts, kOutColor, 1.5f);
	rt_->PopAxisAlignedClip ();

	rt_->PushAxisAlignedClip (v, D2D1_ANTIALIAS_MODE_ALIASED);
	const double depth = controller_->plain (kParamGateDepth);
	for (int i = 0; i < kHistory; ++i)
	{
		const int k = (histPos_ + i) % kHistory;
		const float x0 = v.left + i * w, x1 = x0 + w + 0.5f;
		if (depth > 0.0 && histGate_[k] > 1.0f)
			fillRect (D2D1::RectF (x0, v.top, x1, v.bottom), kGateColor);
		const float y = v.bottom - histVad_[k] * (v.bottom - v.top);
		fillRect (D2D1::RectF (x0, y, x1, v.bottom), kVadColor);
	}
	const float yt = v.bottom - static_cast<float> (controller_->plain (kParamVadThresh) * 0.01) * (v.bottom - v.top);
	for (float x = v.left; x < v.right; x += 8.0f)
		line (x, yt, std::min (v.right, x + 4.0f), yt, Theme::Label);
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);
	rt ()->DrawRectangle (v, brush (), 1.0f);
}

void EditorView::drawInfo (const Layout& l)
{
	const float x0 = l.infoLeft, x1 = l.panelLeft - 12.0f;
	wchar_t buf[96];
	auto row = [&] (int i, const wchar_t* name, const wchar_t* val, D2D1_COLOR_F col) {
		const float y = l.top + i * 42.0f;
		drawText (name, x0, y, x1, y + 16.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
		drawText (val, x0, y + 16.0f, x1, y + 40.0f, readoutFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, col);
	};
	wchar_t a[32], b[32], c[32], d[32];
	swprintf (a, 32, L"%.1f dB", std::max (-120.0, inDb_));
	swprintf (b, 32, L"%.1f dB", std::max (-120.0, outDb_));
	swprintf (c, 32, L"%.0f %%", vad_ * 100.0);
	swprintf (d, 32, L"%.1f dB", gate_);
	row (0, Madoi::tr (L"入力", L"In"), a, Theme::Label);
	row (1, Madoi::tr (L"出力", L"Out"), b, kOutColor);
	row (2, Madoi::tr (L"声らしさ", L"Voice prob."), c, kVadColor);
	row (3, Madoi::tr (L"ゲートで下げている量", L"Gate reduction"), d, gate_ > 1.0 ? Theme::ClipOn : Theme::LabelDim);
	const bool converted = rate_ > 0.0 && std::fabs (rate_ - 48000.0) > 1.0;
	swprintf (buf, 96, converted ? Madoi::tr (L"遅延 約 22 ms(48 kHz に変換して処理)", L"Latency approx. 22 ms (processed at 48 kHz)")
	                             : Madoi::tr (L"遅延 20 ms", L"Latency 20 ms"));
	drawText (buf, x0, l.bottom - 18.0f, x1, l.bottom, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	          Theme::LabelDim);
}

void EditorView::drawControls (const Layout& l)
{
	fillRect (D2D1::RectF (0.0f, l.ctrlTop, l.panelLeft, l.height), Theme::PanelBackground);
	line (0.0f, l.ctrlTop, l.panelLeft, l.ctrlTop, Theme::GridMajor);
	for (int i = 0; i < kKnobs; ++i)
	{
		knobs_[i].setCenter (l.left + 20.0f + i * kKnobSpacing, l.ctrlTop + 58.0f);
		knobs_[i].draw (*this, controller_, Theme::Accent);
	}
	if (controller_->plain (kParamGateDepth) < 0.05)
	{
		const D2D1_POINT_2F c = knobs_[1].center ();
		const float y = c.y + ParamKnob::kRadius + 7.0f;
		fillRect (D2D1::RectF (c.x - 44.0f, y, c.x + 44.0f, y + 18.0f), Theme::PanelBackground);
		drawText (Madoi::tr (L"オフ", L"Off"), c.x - 44.0f, y, c.x + 44.0f, y + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
		          Theme::Label);
	}
	const float tx = l.left + 20.0f + kKnobs * kKnobSpacing;
	drawText (Madoi::tr (L"抑える量: 元の音をこれだけ下げて残す(大きいほど雑音は減るが、声がこもりやすい)", L"Reduction: how far the original is lowered (more = less noise, but a duller voice)"), tx, l.ctrlTop + 20.0f,
	          l.panelLeft - 10.0f, l.ctrlTop + 56.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	drawText (Madoi::tr (L"無声ゲート: 声らしさがしきい値を下回ったら、保持時間の後に全体を下げる", L"Gate: when voice probability drops below the threshold, lower everything after the hold time"), tx, l.ctrlTop + 62.0f,
	          l.panelLeft - 10.0f, l.ctrlTop + 98.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiDenoise プリセット (*.mdns)\0*.mdns\0", L"MadoiDenoise preset (*.mdns)\0*.mdns\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mdns";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiDenoise", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiDenoise", MB_OK | MB_ICONWARNING);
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

} // namespace Denoise
