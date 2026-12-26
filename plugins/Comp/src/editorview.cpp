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

namespace Comp {

namespace {
constexpr float kKnobSpacing = 82.0f;
constexpr double kTopDb = 6.0;      // グラフ・メーターの上端
constexpr double kBottomDb = -60.0; // 下端
constexpr double kGrRange = 24.0;   // 下げ幅の目盛りの範囲
const D2D1_COLOR_F kKneeColor = Theme::AccentFill;
const D2D1_COLOR_F kGrFill = Theme::ReductionFill;
const D2D1_COLOR_F kLevelFill = Theme::LevelFill;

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
    {kParamThreshold, Madoi::tr (L"しきい値", L"Threshold"), 1.0}, {kParamRatio, Madoi::tr (L"比率", L"Ratio"), 0.0},      {kParamKnee, Madoi::tr (L"ニー", L"Knee"), 0.0},
    {kParamAttack, Madoi::tr (L"アタック", L"Attack"), 0.0},    {kParamRelease, Madoi::tr (L"リリース", L"Release"), 0.0}, {kParamMakeup, Madoi::tr (L"メイクアップ", L"Makeup"), 1.0 / 3.0},
    {kParamMix, Madoi::tr (L"ミックス", L"Mix"), 0.0},       {kParamScHpf, Madoi::tr (L"検出の低域カット", L"Detect HPF"), 0.0},
};

double todb (double a) { return 20.0 * std::log10 (std::max (1e-9, a)); }

// 実際の出力レベル(下げ幅・メイクアップ・Mix 込み)
double outputDb (Controller* c, double x)
{
	const double gr = gainReduction (x, c->plain (kParamThreshold), c->plain (kParamRatio), c->plain (kParamKnee));
	const double wet = std::pow (10.0, (c->plain (kParamMakeup) - gr) / 20.0);
	const double mix = c->plain (kParamMix) / 100.0;
	return x + todb (1.0 + (wet - 1.0) * mix);
}
} // namespace

EditorView::EditorView (Controller* controller)
: D2DView (kDefaultWidth, kDefaultHeight, kMinWidth, kMinHeight), controller_ (controller)
{
	if (controller_)
		controller_->addRef ();
	for (int i = 0; i < kKnobs; ++i)
		knobs_[i].setup (kKnobDefs[i].id, kKnobDefs[i].label, kKnobDefs[i].origin);
	for (auto& v : histLevel_)
		v = static_cast<float> (kBottomDb);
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
	l.meterLeft = l.panelLeft - 112.0f;
	l.top = 44.0f;
	l.ctrlTop = l.height - 112.0f;
	l.bottom = std::max (l.top + 40.0f, l.ctrlTop - 28.0f);
	l.curveLeft = 46.0f;
	l.curveRight = l.curveLeft + (l.bottom - l.top);
	l.histLeft = l.curveRight + 48.0f;
	l.histRight = std::max (l.histLeft + 40.0f, l.meterLeft - 24.0f);
	panel_.setBounds (l.panelLeft, l.width, 32.0f, l.height - 28.0f, l.height);
	return l;
}

D2D1_RECT_F EditorView::levelMeterRect (const Layout& l) const
{
	return D2D1::RectF (l.meterLeft + 26.0f, l.top, l.meterLeft + 44.0f, l.bottom);
}

D2D1_RECT_F EditorView::reductionMeterRect (const Layout& l) const
{
	return D2D1::RectF (l.meterLeft + 76.0f, l.top, l.meterLeft + 94.0f, l.bottom);
}

D2D1_RECT_F EditorView::detectRect (const Layout& l, int k) const
{
	const float x = l.curveLeft + 4.0f + kKnobs * kKnobSpacing + k * 62.0f;
	const float y = l.ctrlTop + 46.0f;
	return D2D1::RectF (x, y, x + 58.0f, y + 24.0f);
}

float EditorView::dbToX (const Layout& l, double db) const
{
	const double t = (std::clamp (db, kBottomDb, kTopDb) - kBottomDb) / (kTopDb - kBottomDb);
	return l.curveLeft + static_cast<float> (t) * (l.curveRight - l.curveLeft);
}

double EditorView::xToDb (const Layout& l, float x) const
{
	return kBottomDb + (x - l.curveLeft) / (l.curveRight - l.curveLeft) * (kTopDb - kBottomDb);
}

float EditorView::dbToY (float top, float bottom, double db) const
{
	const double t = (kTopDb - std::clamp (db, kBottomDb, kTopDb)) / (kTopDb - kBottomDb);
	return top + static_cast<float> (t) * (bottom - top);
}

double EditorView::yToDb (float top, float bottom, float y) const
{
	return kTopDb - (y - top) / (bottom - top) * (kTopDb - kBottomDb);
}

float EditorView::grToY (float top, float bottom, double gr) const
{
	return top + static_cast<float> (std::clamp (gr / kGrRange, 0.0, 1.0)) * (bottom - top);
}

//------------------------------------------------------------------------------
// 毎フレームの更新
//------------------------------------------------------------------------------
void EditorView::onFrame (double dt)
{
	computeLayout ();
	SharedState* s = controller_ ? controller_->shared () : nullptr;
	panel_.update (dt, s, controller_ && controller_->clipAutoClear ());

	float red = 0.0f, lev = 0.0f;
	if (s)
	{
		red = s->extra[kExtraReduction].take ();
		lev = s->extra[kExtraLevel].take ();
	}
	const double levDb = lev > 0.0f ? lev - kLevelOffset : -120.0;
	// メーター: 上がるのは即時、下がるのは 1 秒で 30dB
	const double fall = 30.0 * dt;
	reduction_ = std::max (static_cast<double> (red), reduction_ - fall);
	level_ = std::max (levDb, level_ - fall);
	holdAge_ += dt;
	if (red >= holdReduction_ || holdAge_ > 1.5)
	{
		holdReduction_ = std::max (static_cast<double> (red), holdAge_ > 1.5 ? reduction_ : holdReduction_);
		holdAge_ = red >= holdReduction_ ? 0.0 : holdAge_;
	}
	// 履歴: 1/60 秒ごとに 1 つ
	histAcc_ += std::min (dt, 0.5);
	while (histAcc_ >= 1.0 / 60.0)
	{
		histAcc_ -= 1.0 / 60.0;
		histLevel_[histPos_] = static_cast<float> (std::max (levDb, kBottomDb));
		histGr_[histPos_] = red;
		histPos_ = (histPos_ + 1) % kHistory;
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
		drawCurve (l);
		drawHistory (l);
		drawMeters (l);
		drawControls (l);
	}
	panel_.draw (*this, controller_ ? controller_->outputGainDb () : 0.0);
}

void EditorView::drawCurve (const Layout& l)
{
	const D2D1_RECT_F r = curveRect (l);
	fillRect (r, Theme::PlotBottom);
	wchar_t buf[64];
	for (int db = 0; db >= -60; db -= 12)
	{
		const float x = dbToX (l, db), y = dbToY (r.top, r.bottom, db);
		line (x, r.top, x, r.bottom, db == 0 ? Theme::GridMajor : Theme::GridMinor);
		line (r.left, y, r.right, y, db == 0 ? Theme::GridMajor : Theme::GridMinor);
		swprintf (buf, 64, L"%d", db);
		drawText (buf, 0.0f, y - 8.0f, r.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::LabelDim);
		drawText (buf, x - 20.0f, r.bottom + 3.0f, x + 20.0f, r.bottom + 19.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	}
	drawText (Madoi::tr (L"入力 →", L"Input →"), r.right - 80.0f, r.top - 18.0f, r.right, r.top - 2.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::LabelDim);
	drawText (Madoi::tr (L"↑ 出力", L"↑ Output"), r.left, r.top - 18.0f, r.left + 80.0f, r.top - 2.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	const double thr = controller_->plain (kParamThreshold);
	const double knee = controller_->plain (kParamKnee);
	if (knee > 0.0)
		fillRect (D2D1::RectF (dbToX (l, thr - knee * 0.5), r.top, dbToX (l, thr + knee * 0.5), r.bottom), kKneeColor);
	// 1:1 の線
	line (dbToX (l, kBottomDb), dbToY (r.top, r.bottom, kBottomDb), dbToX (l, kTopDb), dbToY (r.top, r.bottom, kTopDb),
	      Theme::ZeroLine);
	// 特性
	std::vector<D2D1_POINT_2F> pts;
	for (int i = 0; i <= 132; ++i)
	{
		const double x = kBottomDb + (kTopDb - kBottomDb) * i / 132.0;
		pts.push_back (D2D1::Point2F (dbToX (l, x), dbToY (r.top, r.bottom, outputDb (controller_, x))));
	}
	strokePolyline (pts, Theme::CurveLine, 2.0f);
	// しきい値
	const bool hot = drag_ == Drag::CurveThreshold;
	const float xt = dbToX (l, thr);
	line (xt, r.top, xt, r.bottom, hot ? Theme::PointHot : Theme::Accent, hot ? 2.0f : 1.0f);
	// いまの検出レベル
	if (level_ > kBottomDb)
	{
		const float px = dbToX (l, level_), py = dbToY (r.top, r.bottom, outputDb (controller_, level_));
		line (px, py, px, r.bottom, Theme::Cursor);
		brush ()->SetColor (Theme::Response);
		rt ()->FillEllipse (D2D1::Ellipse (D2D1::Point2F (px, py), 5.0f, 5.0f), brush ());
	}
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);
	if (hot)
	{
		swprintf (buf, 64, Madoi::tr (L"しきい値 %.1f dB", L"Threshold %.1f dB"), thr);
		drawText (buf, r.left + 6.0f, r.top + 4.0f, r.right - 6.0f, r.top + 22.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::PointHot);
	}
}

void EditorView::drawHistory (const Layout& l)
{
	const D2D1_RECT_F r = histRect (l);
	fillRect (r, Theme::PlotBottom);
	wchar_t buf[64];
	for (int db = 0; db >= -60; db -= 12)
	{
		const float y = dbToY (r.top, r.bottom, db);
		line (r.left, y, r.right, y, Theme::GridMinor);
	}
	// 下げ幅の目盛り(左、上から)
	for (int gr = 6; gr <= 18; gr += 6)
	{
		const float y = grToY (r.top, r.bottom, gr);
		line (r.left - 4.0f, y, r.left, y, Theme::Reduction);
		swprintf (buf, 64, L"-%d", gr);
		drawText (buf, r.left - 40.0f, y - 8.0f, r.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::Reduction);
	}
	drawText (Madoi::tr (L"直近 6 秒(緑 = 検出レベル、ピンク = 下げ幅)", L"Last 6 s (green = detected level, pink = gain reduction)"), r.left, r.top - 18.0f, r.right, r.top - 2.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	const float w = (r.right - r.left) / kHistory;
	for (int i = 0; i < kHistory; ++i)
	{
		const int k = (histPos_ + i) % kHistory;
		const float x0 = r.left + i * w, x1 = x0 + w + 0.5f;
		if (histLevel_[k] > kBottomDb)
			fillRect (D2D1::RectF (x0, dbToY (r.top, r.bottom, histLevel_[k]), x1, r.bottom), kLevelFill);
		if (histGr_[k] > 0.05f)
			fillRect (D2D1::RectF (x0, r.top, x1, grToY (r.top, r.bottom, histGr_[k])), kGrFill);
	}
	const double thr = controller_->plain (kParamThreshold);
	const bool hot = drag_ == Drag::HistThreshold;
	const float yt = dbToY (r.top, r.bottom, thr);
	line (r.left, yt, r.right, yt, hot ? Theme::PointHot : Theme::Accent, hot ? 2.0f : 1.0f);
	swprintf (buf, 64, Madoi::tr (L"しきい値 %.1f", L"Threshold %.1f"), thr);
	drawText (buf, r.right - 120.0f, yt - 18.0f, r.right - 4.0f, yt - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
	          hot ? Theme::PointHot : Theme::Accent);
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);
}

void EditorView::drawMeters (const Layout& l)
{
	const double thr = controller_->plain (kParamThreshold);
	wchar_t buf[32];

	// 検出レベル(しきい値の線つき)
	const D2D1_RECT_F a = levelMeterRect (l);
	drawText (controller_->on (kParamDetect) ? Madoi::tr (L"検出 RMS", L"Detect RMS") : Madoi::tr (L"検出 Peak", L"Detect Peak"), a.left - 26.0f, l.top - 18.0f,
	          a.right + 14.0f, l.top - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	fillRect (a, Theme::MeterBack);
	const float yLev = dbToY (a.top, a.bottom, level_);
	const float yThr = dbToY (a.top, a.bottom, thr);
	if (level_ > kBottomDb)
	{
		fillRect (D2D1::RectF (a.left, std::max (yLev, yThr), a.right, a.bottom), Theme::MeterLow);
		if (yLev < yThr)
			fillRect (D2D1::RectF (a.left, yLev, a.right, yThr), Theme::Reduction);
	}
	for (int db = 0; db > kBottomDb; db -= 12)
	{
		const float y = dbToY (a.top, a.bottom, db);
		line (a.left - 4.0f, y, a.left, y, Theme::GridMajor);
		swprintf (buf, 32, L"%d", db);
		drawText (buf, a.left - 30.0f, y - 7.0f, a.left - 5.0f, y + 7.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::LabelDim);
	}
	const D2D1_COLOR_F tc = drag_ == Drag::MeterThreshold ? Theme::PointHot : Theme::Accent;
	line (a.left - 4.0f, yThr, a.right + 4.0f, yThr, tc, 2.0f);
	fillRect (D2D1::RectF (a.right + 2.0f, yThr - 4.0f, a.right + 8.0f, yThr + 4.0f), tc);
	swprintf (buf, 32, L"%.1f", level_ > kBottomDb ? level_ : kBottomDb);
	drawText (buf, a.left - 16.0f, a.bottom + 3.0f, a.right + 16.0f, a.bottom + 19.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::Label);

	// 下げ幅(上から下へ)
	const D2D1_RECT_F b = reductionMeterRect (l);
	drawText (Madoi::tr (L"下げ幅", L"GR"), b.left - 16.0f, l.top - 18.0f, b.right + 16.0f, l.top - 2.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	fillRect (b, Theme::MeterBack);
	if (reduction_ > 0.05)
		fillRect (D2D1::RectF (b.left, b.top, b.right, grToY (b.top, b.bottom, reduction_)), Theme::Reduction);
	if (holdReduction_ > 0.05)
	{
		const float y = grToY (b.top, b.bottom, holdReduction_);
		line (b.left, y, b.right, y, Theme::MeterHold, 2.0f);
	}
	for (int gr = 6; gr < kGrRange; gr += 6)
	{
		const float y = grToY (b.top, b.bottom, gr);
		line (b.right, y, b.right + 4.0f, y, Theme::GridMajor);
	}
	swprintf (buf, 32, L"-%.1f", reduction_);
	drawText (buf, b.left - 16.0f, b.bottom + 3.0f, b.right + 16.0f, b.bottom + 19.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::Reduction);
}

void EditorView::drawControls (const Layout& l)
{
	fillRect (D2D1::RectF (0.0f, l.ctrlTop, l.panelLeft, l.height), Theme::PanelBackground);
	line (0.0f, l.ctrlTop, l.panelLeft, l.ctrlTop, Theme::GridMajor);
	const float cy = l.ctrlTop + 58.0f;
	for (int i = 0; i < kKnobs; ++i)
	{
		knobs_[i].setCenter (l.curveLeft + 4.0f + i * kKnobSpacing, cy);
		knobs_[i].draw (*this, controller_, Theme::Accent);
	}
	// 検出の低域カット: 最小のときは「オフ」
	if (controller_->plain (kParamScHpf) <= kScHpfOff)
	{
		const D2D1_POINT_2F c = knobs_[7].center ();
		const float y = c.y + ParamKnob::kRadius + 7.0f;
		fillRect (D2D1::RectF (c.x - 40.0f, y, c.x + 40.0f, y + 18.0f), Theme::PanelBackground);
		drawText (Madoi::tr (L"オフ", L"Off"), c.x - 40.0f, y, c.x + 40.0f, y + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
		          Theme::Label);
	}
	const D2D1_RECT_F d0 = detectRect (l, 0), d1 = detectRect (l, 1);
	drawText (Madoi::tr (L"検出", L"Detect"), d0.left, d0.top - 26.0f, d1.right, d0.top - 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
	          Theme::LabelDim);
	drawButton (*this, d0, L"Peak", !controller_->on (kParamDetect));
	drawButton (*this, d1, L"RMS", controller_->on (kParamDetect));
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiComp プリセット (*.mcmp)\0*.mcmp\0", L"MadoiComp preset (*.mcmp)\0*.mcmp\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mcmp";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiComp", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiComp", MB_OK | MB_ICONWARNING);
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
	if (drag_ != Drag::None && controller_)
		controller_->endEdit (kParamThreshold);
	drag_ = Drag::None;
}

EditorView::Drag EditorView::thresholdHit (const Layout& l, float x, float y) const
{
	if (!controller_)
		return Drag::None;
	const double thr = controller_->plain (kParamThreshold);
	if (inRect (curveRect (l), x, y))
		return Drag::CurveThreshold; // 特性のグラフはどこを押してもしきい値
	const D2D1_RECT_F h = histRect (l);
	if (inRect (h, x, y) && std::fabs (y - dbToY (h.top, h.bottom, thr)) <= 6.0f)
		return Drag::HistThreshold;
	const D2D1_RECT_F a = levelMeterRect (l);
	if (x >= a.left - 8.0f && x <= a.right + 10.0f && y >= a.top - 6.0f && y <= a.bottom + 6.0f)
		return Drag::MeterThreshold;
	return Drag::None;
}

void EditorView::dragThreshold (const Layout& l)
{
	double db = 0.0;
	if (drag_ == Drag::CurveThreshold)
		db = xToDb (l, mouseX_);
	else if (drag_ == Drag::HistThreshold)
		db = yToDb (l.top, l.bottom, mouseY_);
	else
		db = yToDb (levelMeterRect (l).top, levelMeterRect (l).bottom, mouseY_);
	const double n = kSpecThreshold.toNormalized (kSpecThreshold.clamp (std::round (db * 10.0) / 10.0));
	controller_->setParamNormalized (kParamThreshold, n);
	controller_->performEdit (kParamThreshold, n);
}

bool EditorView::onWheelNotches (float notches, bool, bool shift)
{
	const Layout l = computeLayout ();
	if (panel_.wheel (mouseX_, mouseY_, notches, shift, controller_))
		return true;
	if (ParamKnob* k = knobAt (mouseX_, mouseY_))
		return k->wheel (mouseX_, mouseY_, notches, shift, controller_);
	if (controller_ && (inRect (curveRect (l), mouseX_, mouseY_) || inRect (histRect (l), mouseX_, mouseY_) ||
	                    thresholdHit (l, mouseX_, mouseY_) == Drag::MeterThreshold))
	{
		controller_->setPlain (kParamThreshold,
		                       controller_->plain (kParamThreshold) + notches * (shift ? 0.1 : 1.0));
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
				dragThreshold (l);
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
			for (int k = 0; k < 2; ++k)
				if (inRect (detectRect (l, k), mouseX_, mouseY_))
				{
					editParam (controller_, kParamDetect, k ? 1.0 : 0.0);
					return 0;
				}
			if (ParamKnob* k = knobAt (mouseX_, mouseY_))
			{
				if (k->mouseDown (mouseX_, mouseY_, controller_))
					SetCapture (hwnd_);
				return 0;
			}
			const Drag d = thresholdHit (l, mouseX_, mouseY_);
			if (d != Drag::None)
			{
				drag_ = d;
				controller_->beginEdit (kParamThreshold);
				dragThreshold (l);
				SetCapture (hwnd_);
			}
			return 0;
		}
		case WM_LBUTTONUP:
		{
			bool handled = panel_.mouseUp (controller_);
			if (ParamKnob* k = draggingKnob ())
				handled = k->mouseUp (controller_);
			if (drag_ != Drag::None)
			{
				controller_->endEdit (kParamThreshold);
				drag_ = Drag::None;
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
			else if (thresholdHit (l, mouseX_, mouseY_) != Drag::None)
				controller_->setPlain (kParamThreshold, kSpecThreshold.def);
			return 0;
		}
		case WM_SETCURSOR:
			if (LOWORD (lp) == HTCLIENT)
			{
				const Layout l = computeLayout ();
				LPCWSTR id = IDC_ARROW;
				const Drag d = drag_ != Drag::None ? drag_ : thresholdHit (l, mouseX_, mouseY_);
				if (panel_.knobDragging () || panel_.hitKnob (mouseX_, mouseY_) || draggingKnob () ||
				    knobAt (mouseX_, mouseY_) || d == Drag::HistThreshold || d == Drag::MeterThreshold)
					id = IDC_SIZENS;
				else if (d == Drag::CurveThreshold)
					id = IDC_SIZEWE;
				else if (inRect (presetRect (), mouseX_, mouseY_) || inRect (detectRect (l, 0), mouseX_, mouseY_) ||
				         inRect (detectRect (l, 1), mouseX_, mouseY_))
					id = IDC_HAND;
				SetCursor (LoadCursorW (nullptr, id));
				return TRUE;
			}
			break;
		default: break;
	}
	return D2DView::handleMessage (msg, wp, lp);
}

} // namespace Comp
