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

namespace MultiComp {

namespace {
constexpr double kMinHz = 20.0, kMaxHz = 20000.0;
constexpr double kGraphTopDb = 12.0, kGraphBottomDb = -24.0;
constexpr double kLevelTop = 6.0, kLevelBottom = -60.0;
constexpr double kGrRange = 24.0;
const D2D1_COLOR_F kBandColor[kBands] = {Theme::SpecLine, Theme::Response, Theme::CurveLine};
const wchar_t* kBandName[kBands] = {Madoi::tr (L"低域", L"Low"), Madoi::tr (L"中域", L"Mid"), Madoi::tr (L"高域", L"High")};
const wchar_t* kButtonLabel[4] = {Madoi::tr (L"オン", L"On"), Madoi::tr (L"ソロ", L"Solo"), L"Peak", L"RMS"};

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
	int item;
	const wchar_t* label;
	double origin;
};
const KnobDef kBandKnobDefs[] = {
    {kBandThreshold, Madoi::tr (L"しきい値", L"Threshold"), 1.0}, {kBandRatio, Madoi::tr (L"比率", L"Ratio"), 0.0}, {kBandGain, Madoi::tr (L"ゲイン", L"Gain"), 0.5},
    {kBandAttack, Madoi::tr (L"アタック", L"Attack"), 0.0},    {kBandRelease, Madoi::tr (L"リリース", L"Release"), 0.0},
};
struct GlobalDef
{
	ParamID id;
	const wchar_t* label;
	double origin;
};
const GlobalDef kGlobalDefs[] = {
    {kParamXoverLow, Madoi::tr (L"低 / 中の境目", L"Low / Mid split"), 0.0}, {kParamXoverHigh, Madoi::tr (L"中 / 高の境目", L"Mid / High split"), 0.0},
    {kParamKnee, Madoi::tr (L"ニー", L"Knee"), 0.0},              {kParamMaster, Madoi::tr (L"マスター", L"Master"), 0.5},
};

D2D1_COLOR_F withAlpha (D2D1_COLOR_F c, float a)
{
	c.a = a;
	return c;
}
} // namespace

EditorView::EditorView (Controller* controller)
: D2DView (kDefaultWidth, kDefaultHeight, kMinWidth, kMinHeight), controller_ (controller)
{
	if (controller_)
		controller_->addRef ();
	for (int b = 0; b < kBands; ++b)
		for (int i = 0; i < kBandKnobs; ++i)
			knobs_[b * kBandKnobs + i].setup (bandParam (b, kBandKnobDefs[i].item), kBandKnobDefs[i].label,
			                                  kBandKnobDefs[i].origin);
	for (int i = 0; i < kGlobalKnobs; ++i)
		knobs_[kBands * kBandKnobs + i].setup (kGlobalDefs[i].id, kGlobalDefs[i].label, kGlobalDefs[i].origin);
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
	l.top = 44.0f;
	l.right = l.panelLeft - 190.0f;
	l.bandTop = l.height - 300.0f;
	l.bottom = std::max (l.top + 60.0f, l.bandTop - 26.0f);
	l.colWidth = (l.panelLeft - 8.0f) / kBands;
	panel_.setBounds (l.panelLeft, l.width, 32.0f, l.height - 28.0f, l.height);
	return l;
}

D2D1_RECT_F EditorView::buttonRect (const Layout& l, int band, int button) const
{
	const float x = colLeft (l, band) + 12.0f + button * 54.0f + (button >= kBtnPeak ? 22.0f : 0.0f);
	const float y = l.bandTop + 32.0f;
	return D2D1::RectF (x, y, x + 50.0f, y + 24.0f);
}

D2D1_RECT_F EditorView::levelMeterRect (const Layout& l, int band) const
{
	const float x = colLeft (l, band) + l.colWidth - 76.0f;
	return D2D1::RectF (x, l.bandTop + 82.0f, x + 14.0f, l.height - 30.0f);
}

D2D1_RECT_F EditorView::reductionMeterRect (const Layout& l, int band) const
{
	const float x = colLeft (l, band) + l.colWidth - 34.0f;
	return D2D1::RectF (x, l.bandTop + 82.0f, x + 14.0f, l.height - 30.0f);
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

float EditorView::gainToY (const Layout& l, double db) const
{
	const double t = (kGraphTopDb - std::clamp (db, kGraphBottomDb, kGraphTopDb)) / (kGraphTopDb - kGraphBottomDb);
	return l.top + static_cast<float> (t) * (l.bottom - l.top);
}

float EditorView::levelToY (const D2D1_RECT_F& r, double db) const
{
	const double t = (kLevelTop - std::clamp (db, kLevelBottom, kLevelTop)) / (kLevelTop - kLevelBottom);
	return r.top + static_cast<float> (t) * (r.bottom - r.top);
}

double EditorView::yToLevel (const D2D1_RECT_F& r, float y) const
{
	return kLevelTop - (y - r.top) / (r.bottom - r.top) * (kLevelTop - kLevelBottom);
}

float EditorView::grToY (const D2D1_RECT_F& r, double gr) const
{
	return r.top + static_cast<float> (std::clamp (gr / kGrRange, 0.0, 1.0)) * (r.bottom - r.top);
}

void EditorView::bandEdges (int band, double& lo, double& hi)
{
	const double x1 = controller_->plain (kParamXoverLow);
	const double x2 = effectiveXoverHigh (x1, controller_->plain (kParamXoverHigh));
	lo = band == 0 ? kMinHz : (band == 1 ? x1 : x2);
	hi = band == 0 ? x1 : (band == 1 ? x2 : kMaxHz);
}

//------------------------------------------------------------------------------
// 毎フレームの更新
//------------------------------------------------------------------------------
void EditorView::onFrame (double dt)
{
	computeLayout ();
	SharedState* s = controller_ ? controller_->shared () : nullptr;
	panel_.update (dt, s, controller_ && controller_->clipAutoClear ());
	const double fall = 30.0 * dt;
	for (int b = 0; b < kBands; ++b)
	{
		float red = 0.0f, lev = 0.0f;
		if (s)
		{
			red = s->extra[kExtraReduction + b].take ();
			lev = s->extra[kExtraLevel + b].take ();
		}
		const double levDb = lev > 0.0f ? lev - kLevelOffset : -120.0;
		reduction_[b] = std::max (static_cast<double> (red), reduction_[b] - fall);
		level_[b] = std::max (levDb, level_[b] - fall);
		holdAge_[b] += dt;
		if (red >= holdReduction_[b] || holdAge_[b] > 1.5)
		{
			holdReduction_[b] = std::max (static_cast<double> (red), holdAge_[b] > 1.5 ? reduction_[b] : holdReduction_[b]);
			holdAge_[b] = red >= holdReduction_[b] ? 0.0 : holdAge_[b];
		}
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
		drawGlobal (l);
		fillRect (D2D1::RectF (0.0f, l.bandTop, l.panelLeft, l.height), Theme::PanelBackground);
		line (0.0f, l.bandTop, l.panelLeft, l.bandTop, Theme::GridMajor);
		for (int b = 0; b < kBands; ++b)
			drawBand (l, b);
	}
	panel_.draw (*this, controller_ ? controller_->outputGainDb () : 0.0);
}

void EditorView::drawGraph (const Layout& l)
{
	const D2D1_RECT_F r = D2D1::RectF (l.left, l.top, l.right, l.bottom);
	fillRect (r, Theme::PlotBottom);
	wchar_t buf[64];
	// 目盛り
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
	for (int db = 12; db >= -24; db -= 6)
	{
		const float y = gainToY (l, db);
		line (l.left, y, l.right, y, db == 0 ? Theme::ZeroLine : Theme::GridMinor);
		swprintf (buf, 64, L"%+d", db);
		drawText (db == 0 ? L"0" : buf, 0.0f, y - 8.0f, l.left - 6.0f, y + 8.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::LabelDim);
	}

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	bool anySolo = false;
	for (int b = 0; b < kBands; ++b)
		anySolo = anySolo || controller_->on (bandParam (b, kBandSolo));
	const double master = controller_->plain (kParamMaster);
	for (int b = 0; b < kBands; ++b)
	{
		double lo, hi;
		bandEdges (b, lo, hi);
		const float x0 = freqToX (l, lo), x1 = freqToX (l, hi);
		const bool active = controller_->on (bandParam (b, kBandActive));
		const bool audible = !anySolo || controller_->on (bandParam (b, kBandSolo));
		fillRect (D2D1::RectF (x0, l.top, x1, l.bottom), withAlpha (kBandColor[b], audible ? 0.08f : 0.02f));
		if (!audible)
			continue;
		const double base = (active ? controller_->plain (bandParam (b, kBandGain)) : 0.0) + master;
		const float yBase = gainToY (l, base);
		if (active && reduction_[b] > 0.05)
			fillRect (D2D1::RectF (x0 + 2.0f, yBase, x1 - 2.0f, gainToY (l, base - reduction_[b])), withAlpha (Theme::Reduction, 0.55f));
		if (active && holdReduction_[b] > 0.05)
		{
			const float yh = gainToY (l, base - holdReduction_[b]);
			line (x0 + 2.0f, yh, x1 - 2.0f, yh, withAlpha (Theme::MeterHold, 0.6f));
		}
		line (x0, yBase, x1, yBase, active ? kBandColor[b] : Theme::LabelDim, 2.0f);
	}
	// 境目
	for (int k = 0; k < 2; ++k)
	{
		const double f = k == 0 ? controller_->plain (kParamXoverLow)
		                        : effectiveXoverHigh (controller_->plain (kParamXoverLow), controller_->plain (kParamXoverHigh));
		const bool hot = drag_ == Drag::Xover && dragIndex_ == k;
		const float x = freqToX (l, f);
		line (x, l.top, x, l.bottom, hot ? Theme::PointHot : Theme::Label, hot ? 2.0f : 1.0f);
		fillRect (D2D1::RectF (x - 5.0f, l.bottom - 10.0f, x + 5.0f, l.bottom), hot ? Theme::PointHot : Theme::Label);
	}
	if (hover_ && drag_ == Drag::None && inRect (r, mouseX_, mouseY_))
		line (mouseX_, l.top, mouseX_, l.bottom, Theme::Cursor);
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);

	// 読み取り
	if (drag_ == Drag::Xover)
	{
		paramText (controller_, dragIndex_ == 0 ? kParamXoverLow : kParamXoverHigh, buf, 64);
		drawText (buf, l.right - 200.0f, 8.0f, l.right, 28.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::PointHot);
	}
	else if (hover_ && inRect (r, mouseX_, mouseY_))
	{
		wchar_t f[32];
		formatFreq (f, 32, xToFreq (l, mouseX_));
		drawText (f, l.right - 200.0f, 8.0f, l.right, 28.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::Label);
	}
	else
		drawText (Madoi::tr (L"線 = 帯域のゲイン、ピンク = いまの下げ幅", L"Line = band gain, pink = current gain reduction"), l.right - 360.0f, 8.0f, l.right, 28.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::LabelDim);
}

void EditorView::drawGlobal (const Layout& l)
{
	const float x0 = l.right + 50.0f, x1 = l.right + 140.0f;
	const float y0 = l.top + 40.0f, y1 = l.top + 130.0f;
	const D2D1_POINT_2F pos[kGlobalKnobs] = {{x0, y0}, {x1, y0}, {x0, y1}, {x1, y1}};
	for (int i = 0; i < kGlobalKnobs; ++i)
	{
		ParamKnob& k = knobs_[kBands * kBandKnobs + i];
		k.setCenter (pos[i].x, pos[i].y);
		k.draw (*this, controller_, Theme::Accent);
	}
}

void EditorView::drawBand (const Layout& l, int b)
{
	const float x = colLeft (l, b);
	wchar_t buf[96], f0[32], f1[32];
	if (b > 0)
		line (x, l.bandTop + 6.0f, x, l.height - 6.0f, Theme::GridMajor);
	double lo, hi;
	bandEdges (b, lo, hi);
	formatFreq (f0, 32, lo);
	formatFreq (f1, 32, hi);
	if (b == 0)
		swprintf (buf, 96, Madoi::tr (L"%ls  〜 %ls", L"%ls  ~ %ls"), kBandName[b], f1);
	else if (b == kBands - 1)
		swprintf (buf, 96, Madoi::tr (L"%ls  %ls 〜", L"%ls  %ls ~"), kBandName[b], f0);
	else
		swprintf (buf, 96, Madoi::tr (L"%ls  %ls 〜 %ls", L"%ls  %ls ~ %ls"), kBandName[b], f0, f1);
	fillRect (D2D1::RectF (x + 12.0f, l.bandTop + 13.0f, x + 24.0f, l.bandTop + 17.0f), kBandColor[b]);
	drawText (buf, x + 30.0f, l.bandTop + 5.0f, x + l.colWidth - 8.0f, l.bandTop + 25.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::Label);

	const bool active = controller_->on (bandParam (b, kBandActive));
	const bool rms = controller_->on (bandParam (b, kBandDetect));
	const bool state[4] = {active, controller_->on (bandParam (b, kBandSolo)), !rms, rms};
	for (int k = 0; k < kButtons; ++k)
		drawButton (*this, buttonRect (l, b, k), kButtonLabel[k], state[k]);

	for (int i = 0; i < kBandKnobs; ++i)
	{
		ParamKnob& k = knobs_[b * kBandKnobs + i];
		const int row = i < 3 ? 0 : 1, col = i < 3 ? i : i - 3;
		k.setCenter (x + 40.0f + col * 72.0f, l.bandTop + 122.0f + row * 100.0f);
		k.draw (*this, controller_, active ? Theme::Accent : Theme::KnobTrack);
	}

	// 検出レベル(しきい値の線つき)
	const D2D1_RECT_F a = levelMeterRect (l, b);
	const double thr = controller_->plain (bandParam (b, kBandThreshold));
	drawText (Madoi::tr (L"検出", L"Detect"), a.left - 20.0f, a.top - 20.0f, a.right + 20.0f, a.top - 4.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	fillRect (a, Theme::MeterBack);
	const float yLev = levelToY (a, level_[b]), yThr = levelToY (a, thr);
	if (level_[b] > kLevelBottom)
	{
		fillRect (D2D1::RectF (a.left, std::max (yLev, yThr), a.right, a.bottom), Theme::MeterLow);
		if (yLev < yThr && active)
			fillRect (D2D1::RectF (a.left, yLev, a.right, yThr), Theme::Reduction);
	}
	for (int db = 0; db > kLevelBottom; db -= 12)
	{
		const float y = levelToY (a, db);
		line (a.left - 4.0f, y, a.left, y, Theme::GridMajor);
		swprintf (buf, 96, L"%d", db);
		drawText (buf, a.left - 30.0f, y - 7.0f, a.left - 5.0f, y + 7.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::LabelDim);
	}
	const bool hot = drag_ == Drag::Threshold && dragIndex_ == b;
	const D2D1_COLOR_F tc = hot ? Theme::PointHot : (active ? Theme::Accent : Theme::LabelDim);
	line (a.left - 4.0f, yThr, a.right + 4.0f, yThr, tc, 2.0f);
	fillRect (D2D1::RectF (a.right + 2.0f, yThr - 4.0f, a.right + 8.0f, yThr + 4.0f), tc);

	// 下げ幅
	const D2D1_RECT_F m = reductionMeterRect (l, b);
	drawText (Madoi::tr (L"下げ幅", L"GR"), m.left - 22.0f, m.top - 20.0f, m.right + 22.0f, m.top - 4.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	fillRect (m, Theme::MeterBack);
	if (reduction_[b] > 0.05)
		fillRect (D2D1::RectF (m.left, m.top, m.right, grToY (m, reduction_[b])), Theme::Reduction);
	if (holdReduction_[b] > 0.05)
	{
		const float y = grToY (m, holdReduction_[b]);
		line (m.left, y, m.right, y, Theme::MeterHold, 2.0f);
	}
	for (int gr = 6; gr < kGrRange; gr += 6)
	{
		const float y = grToY (m, gr);
		line (m.right, y, m.right + 4.0f, y, Theme::GridMajor);
	}
	swprintf (buf, 96, L"-%.1f", reduction_[b]);
	drawText (buf, m.left - 22.0f, m.bottom + 3.0f, m.right + 22.0f, m.bottom + 19.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::Reduction);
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiMultiComp プリセット (*.mmcp)\0*.mmcp\0", L"MadoiMultiComp preset (*.mmcp)\0*.mmcp\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mmcp";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiMultiComp", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiMultiComp", MB_OK | MB_ICONWARNING);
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
	if (controller_)
	{
		if (drag_ == Drag::Xover)
			controller_->endEdit (dragIndex_ == 0 ? kParamXoverLow : kParamXoverHigh);
		else if (drag_ == Drag::Threshold)
			controller_->endEdit (bandParam (dragIndex_, kBandThreshold));
	}
	drag_ = Drag::None;
	dragIndex_ = -1;
}

int EditorView::xoverAt (const Layout& l, float x, float y)
{
	if (!controller_ || y < l.top || y > l.bottom || x < l.left - 6.0f || x > l.right + 6.0f)
		return -1;
	const double f1 = controller_->plain (kParamXoverLow);
	const float x1 = freqToX (l, f1);
	const float x2 = freqToX (l, effectiveXoverHigh (f1, controller_->plain (kParamXoverHigh)));
	const float d1 = std::fabs (x - x1), d2 = std::fabs (x - x2);
	if (d2 <= 6.0f && d2 <= d1)
		return 1;
	if (d1 <= 6.0f)
		return 0;
	return -1;
}

int EditorView::meterAt (const Layout& l, float x, float y)
{
	for (int b = 0; b < kBands; ++b)
	{
		const D2D1_RECT_F a = levelMeterRect (l, b);
		if (x >= a.left - 8.0f && x <= a.right + 10.0f && y >= a.top - 6.0f && y <= a.bottom + 6.0f)
			return b;
	}
	return -1;
}

void EditorView::dragMove (const Layout& l)
{
	if (drag_ == Drag::Xover)
	{
		const ParamID id = dragIndex_ == 0 ? kParamXoverLow : kParamXoverHigh;
		const double hz = specOf (id).clamp (xToFreq (l, mouseX_));
		const double n = specOf (id).toNormalized (hz);
		controller_->setParamNormalized (id, n);
		controller_->performEdit (id, n);
	}
	else if (drag_ == Drag::Threshold)
	{
		const ParamID id = bandParam (dragIndex_, kBandThreshold);
		const double db = kSpecThreshold.clamp (std::round (yToLevel (levelMeterRect (l, dragIndex_), mouseY_) * 10.0) / 10.0);
		const double n = kSpecThreshold.toNormalized (db);
		controller_->setParamNormalized (id, n);
		controller_->performEdit (id, n);
	}
}

bool EditorView::onWheelNotches (float notches, bool, bool shift)
{
	const Layout l = computeLayout ();
	if (panel_.wheel (mouseX_, mouseY_, notches, shift, controller_))
		return true;
	if (ParamKnob* k = knobAt (mouseX_, mouseY_))
		return k->wheel (mouseX_, mouseY_, notches, shift, controller_);
	const int b = meterAt (l, mouseX_, mouseY_);
	if (b >= 0 && controller_)
	{
		const ParamID id = bandParam (b, kBandThreshold);
		controller_->setPlain (id, controller_->plain (id) + notches * (shift ? 0.1 : 1.0));
		return true;
	}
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
			else if (drag_ != Drag::None && controller_)
				dragMove (l);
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
			for (int b = 0; b < kBands; ++b)
				for (int k = 0; k < kButtons; ++k)
					if (inRect (buttonRect (l, b, k), mouseX_, mouseY_))
					{
						if (k == kBtnActive)
							controller_->toggle (bandParam (b, kBandActive));
						else if (k == kBtnSolo)
							controller_->toggle (bandParam (b, kBandSolo));
						else
							editParam (controller_, bandParam (b, kBandDetect), k == kBtnRms ? 1.0 : 0.0);
						return 0;
					}
			if (ParamKnob* k = knobAt (mouseX_, mouseY_))
			{
				if (k->mouseDown (mouseX_, mouseY_, controller_))
					SetCapture (hwnd_);
				return 0;
			}
			const int x = xoverAt (l, mouseX_, mouseY_);
			const int m = meterAt (l, mouseX_, mouseY_);
			if (x >= 0)
			{
				drag_ = Drag::Xover;
				dragIndex_ = x;
				controller_->beginEdit (x == 0 ? kParamXoverLow : kParamXoverHigh);
				SetCapture (hwnd_);
			}
			else if (m >= 0)
			{
				drag_ = Drag::Threshold;
				dragIndex_ = m;
				controller_->beginEdit (bandParam (m, kBandThreshold));
				dragMove (l);
				SetCapture (hwnd_);
			}
			return 0;
		}
		case WM_LBUTTONUP:
		{
			bool handled = panel_.mouseUp (controller_);
			if (ParamKnob* k = draggingKnob ())
				handled = k->mouseUp (controller_);
			if (drag_ != Drag::None && controller_)
			{
				controller_->endEdit (drag_ == Drag::Xover ? (dragIndex_ == 0 ? kParamXoverLow : kParamXoverHigh)
				                                           : bandParam (dragIndex_, kBandThreshold));
				drag_ = Drag::None;
				dragIndex_ = -1;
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
			else if (const int b = meterAt (l, mouseX_, mouseY_); b >= 0)
				controller_->setPlain (bandParam (b, kBandThreshold), kSpecThreshold.def);
			else if (const int x = xoverAt (l, mouseX_, mouseY_); x >= 0)
				controller_->setPlain (x == 0 ? kParamXoverLow : kParamXoverHigh,
				                       x == 0 ? kSpecXoverLow.def : kSpecXoverHigh.def);
			return 0;
		}
		case WM_SETCURSOR:
			if (LOWORD (lp) == HTCLIENT)
			{
				const Layout l = computeLayout ();
				LPCWSTR id = IDC_ARROW;
				bool onButton = inRect (presetRect (), mouseX_, mouseY_);
				for (int b = 0; b < kBands && !onButton; ++b)
					for (int k = 0; k < kButtons; ++k)
						onButton = onButton || inRect (buttonRect (l, b, k), mouseX_, mouseY_);
				if (panel_.knobDragging () || panel_.hitKnob (mouseX_, mouseY_) || draggingKnob () ||
				    knobAt (mouseX_, mouseY_) || drag_ == Drag::Threshold || meterAt (l, mouseX_, mouseY_) >= 0)
					id = IDC_SIZENS;
				else if (drag_ == Drag::Xover || xoverAt (l, mouseX_, mouseY_) >= 0)
					id = IDC_SIZEWE;
				else if (onButton)
					id = IDC_HAND;
				SetCursor (LoadCursorW (nullptr, id));
				return TRUE;
			}
			break;
		default: break;
	}
	return D2DView::handleMessage (msg, wp, lp);
}

} // namespace MultiComp
