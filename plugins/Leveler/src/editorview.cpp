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

namespace Leveler {

namespace {
constexpr float kKnobSpacing = 80.0f;
constexpr double kTopDb = 0.0;      // 大きさのグラフ・メーターの上端
constexpr double kBottomDb = -66.0; // 下端
constexpr double kRideSpan = 24.0;  // 補正量のグラフは ±24dB
const D2D1_COLOR_F kInFill = {0.62f, 0.58f, 0.88f, 0.30f};
const D2D1_COLOR_F kOutLine = {0.38f, 0.94f, 0.92f, 1.0f};
const D2D1_COLOR_F kUpFill = {0.20f, 0.78f, 0.72f, 0.55f};
const D2D1_COLOR_F kDownFill = {1.00f, 0.55f, 0.30f, 0.55f};
const D2D1_COLOR_F kIdle = {0.70f, 0.80f, 1.00f, 0.10f};
const D2D1_COLOR_F kSens = {0.98f, 0.74f, 0.26f, 1.0f};
const D2D1_COLOR_F kLampOn = {0.30f, 0.90f, 0.55f, 1.0f};
const D2D1_COLOR_F kLampOff = {0.18f, 0.22f, 0.30f, 1.0f};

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
    {kParamTarget, Madoi::tr (L"目標", L"Target"), 1.0},           {kParamAmount, Madoi::tr (L"寄せる割合", L"Amount"), 0.0},   {kParamRangeDown, Madoi::tr (L"下げる上限", L"Max cut"), 0.0},
    {kParamRangeUp, Madoi::tr (L"上げる上限", L"Max boost"), 0.0},    {kParamSensitivity, Madoi::tr (L"感度", L"Sensitivity"), 0.0},     {kParamSpeed, Madoi::tr (L"速さ(時定数)", L"Speed"), 0.0},
    {kParamMusicFollow, Madoi::tr (L"音楽に寄せる", L"Music follow"), 0.0}, {kParamMusicOffset, Madoi::tr (L"音楽との差", L"Music offset"), 0.0},
};

} // namespace

EditorView::EditorView (Controller* controller)
: D2DView (kDefaultWidth, kDefaultHeight, kMinWidth, kMinHeight), controller_ (controller)
{
	if (controller_)
		controller_->addRef ();
	for (int i = 0; i < kKnobs; ++i)
		knobs_[i].setup (kKnobDefs[i].id, kKnobDefs[i].label, kKnobDefs[i].origin);
	for (int i = 0; i < kHistory; ++i)
	{
		histIn_[i] = histOut_[i] = static_cast<float> (kBottomDb);
		histTarget_[i] = static_cast<float> (kSpecTarget.def);
	}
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
	l.meterLeft = l.panelLeft - 150.0f;
	l.ctrlTop = l.height - 112.0f;
	l.left = 46.0f;
	l.right = std::max (l.left + 40.0f, l.meterLeft - 24.0f);
	l.levelTop = 52.0f;
	const float rideBottom = std::max (l.levelTop + 80.0f, l.ctrlTop - 26.0f);
	l.levelBottom = l.levelTop + (rideBottom - l.levelTop) * 0.62f;
	l.rideTop = l.levelBottom + 24.0f;
	l.rideBottom = rideBottom;
	panel_.setBounds (l.panelLeft, l.width, 32.0f, l.height - 28.0f, l.height);
	return l;
}

D2D1_RECT_F EditorView::meterRect (const Layout& l, int i) const
{
	const float x = l.meterLeft + 30.0f + i * 44.0f;
	return D2D1::RectF (x, l.levelTop, x + 18.0f, l.rideBottom);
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

float EditorView::rideToY (float top, float bottom, double db) const
{
	const double t = 0.5 - std::clamp (db, -kRideSpan, kRideSpan) / (2.0 * kRideSpan);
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
		const float in = s->extra[kExtraInLevel].take ();
		const float out = s->extra[kExtraOutLevel].take ();
		const float rmax = s->extra[kExtraRideMax].take ();
		const float rminNeg = s->extra[kExtraRideMinNeg].take ();
		const bool active = s->extra[kExtraActive].take () > 0.5f;
		const float music = s->extra[kExtraMusicLevel].take ();
		const float target = s->extra[kExtraTarget].take ();
		noExternalFor_ = s->extra[kExtraExternal].take () > 0.5f ? 0.0 : noExternalFor_ + dt;

		const double inDb = in > 0.0f ? in - kOffset : -200.0;
		const double outDb = out > 0.0f ? out - kOffset : -200.0;
		// メーター: 上がるのは即時、下がるのは 1 秒で 30dB
		const double fall = 30.0 * dt;
		inLevel_ = std::max (inDb, inLevel_ - fall);
		outLevel_ = std::max (outDb, outLevel_ - fall);
		if (rmax > 0.0f && rminNeg > 0.0f)
			ride_ = 0.5 * ((rmax - kOffset) + (kOffset - rminNeg));
		if (music > 0.0f)
			music_ = music - kOffset;
		else if (noExternalFor_ > 0.5)
			music_ = -200.0;
		if (target > 0.0f)
			target_ = target - kOffset;
		activeFor_ = active ? 0.0 : activeFor_ + dt;

		accIn_ = std::max (accIn_, static_cast<float> (inDb));
		accOut_ = std::max (accOut_, static_cast<float> (outDb));
		accRide_ = static_cast<float> (ride_);
		accActive_ = accActive_ || active;
	}
	else
	{
		target_ = controller_ ? controller_->plain (kParamTarget) : kSpecTarget.def;
	}

	// 履歴: 1/30 秒ごとに 1 つ
	histAcc_ += std::min (dt, 0.5);
	while (histAcc_ >= 1.0 / 30.0)
	{
		histAcc_ -= 1.0 / 30.0;
		histIn_[histPos_] = static_cast<float> (std::max<double> (accIn_, kBottomDb));
		histOut_[histPos_] = static_cast<float> (std::max<double> (accOut_, kBottomDb));
		histRide_[histPos_] = accRide_;
		histActive_[histPos_] = accActive_;
		histTarget_[histPos_] = static_cast<float> (target_);
		histPos_ = (histPos_ + 1) % kHistory;
		accIn_ = accOut_ = -200.0f;
		accActive_ = false;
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
		drawLevelHistory (l);
		drawRideHistory (l);
		drawMeters (l);
		drawControls (l);
	}
	panel_.draw (*this, controller_ ? controller_->outputGainDb () : 0.0);
}

void EditorView::drawLevelHistory (const Layout& l)
{
	const D2D1_RECT_F r = levelRect (l);
	fillRect (r, Theme::PlotBottom);
	wchar_t buf[96];
	for (int db = 0; db >= kBottomDb; db -= 12)
	{
		const float y = dbToY (r.top, r.bottom, db);
		line (r.left, y, r.right, y, Theme::GridMinor);
		swprintf (buf, 96, L"%d", db);
		drawText (buf, r.left - 40.0f, y - 8.0f, r.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::LabelDim);
	}
	drawText (Madoi::tr (L"直近 12 秒の大きさ(紫 = 入力、青緑 = 出力、実線 = 目標、点線 = 感度)", L"Last 12 s level (purple = input, teal = output, solid = target, dotted = sensitivity)"), r.left, r.top - 18.0f, r.right,
	          r.top - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	const float w = (r.right - r.left) / kHistory;
	std::vector<D2D1_POINT_2F> outPts, tgtPts;
	outPts.reserve (kHistory);
	tgtPts.reserve (kHistory);
	for (int i = 0; i < kHistory; ++i)
	{
		const int k = (histPos_ + i) % kHistory;
		const float x0 = r.left + i * w, x1 = x0 + w + 0.5f;
		if (histIn_[k] > kBottomDb)
			fillRect (D2D1::RectF (x0, dbToY (r.top, r.bottom, histIn_[k]), x1, r.bottom), kInFill);
		outPts.push_back (D2D1::Point2F (x0 + 0.5f * w, dbToY (r.top, r.bottom, histOut_[k])));
		tgtPts.push_back (D2D1::Point2F (x0 + 0.5f * w, dbToY (r.top, r.bottom, histTarget_[k])));
	}
	strokePolyline (outPts, kOutLine, 1.5f);
	// 目標(音楽に寄せているときは動く)。今の設定値の線はドラッグ用に太く
	strokePolyline (tgtPts, Theme::Accent, 1.0f);
	const double tgt = controller_->plain (kParamTarget);
	const bool hotT = drag_ == Drag::Target;
	const float yt = dbToY (r.top, r.bottom, tgt);
	line (r.right - 60.0f, yt, r.right, yt, hotT ? Theme::PointHot : Theme::Accent, hotT ? 3.0f : 2.0f);
	swprintf (buf, 96, Madoi::tr (L"目標 %.1f", L"Target %.1f"), tgt);
	drawText (buf, r.right - 160.0f, yt - 18.0f, r.right - 4.0f, yt - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
	          hotT ? Theme::PointHot : Theme::Accent);
	// 感度
	const double sens = controller_->plain (kParamSensitivity);
	const bool hotS = drag_ == Drag::Sensitivity;
	const float ys = dbToY (r.top, r.bottom, sens);
	for (float x = r.left; x < r.right; x += 8.0f)
		line (x, ys, std::min (r.right, x + 4.0f), ys, hotS ? Theme::PointHot : kSens, hotS ? 2.0f : 1.0f);
	swprintf (buf, 96, Madoi::tr (L"感度 %.1f", L"Sens %.1f"), sens);
	drawText (buf, r.left + 4.0f, ys - 18.0f, r.left + 160.0f, ys - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	          hotS ? Theme::PointHot : kSens);
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);
}

void EditorView::drawRideHistory (const Layout& l)
{
	const D2D1_RECT_F r = rideRect (l);
	fillRect (r, Theme::PlotBottom);
	wchar_t buf[64];
	for (int db = -24; db <= 24; db += 12)
	{
		const float y = rideToY (r.top, r.bottom, db);
		line (r.left, y, r.right, y, db == 0 ? Theme::ZeroLine : Theme::GridMinor);
		swprintf (buf, 64, L"%+d", db);
		drawText (db == 0 ? L"0" : buf, r.left - 40.0f, y - 8.0f, r.left - 6.0f, y + 8.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::LabelDim);
	}
	drawText (Madoi::tr (L"補正量(青緑 = 上げる、橙 = 下げる、薄い所 = 声が無く補正を保っている間)", L"Ride (teal = boost, orange = cut, faint = holding while no voice)"), r.left, r.top - 18.0f, r.right,
	          r.top - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	const float w = (r.right - r.left) / kHistory;
	const float y0 = rideToY (r.top, r.bottom, 0.0);
	for (int i = 0; i < kHistory; ++i)
	{
		const int k = (histPos_ + i) % kHistory;
		const float x0 = r.left + i * w, x1 = x0 + w + 0.5f;
		const float y = rideToY (r.top, r.bottom, histRide_[k]);
		if (!histActive_[k])
			fillRect (D2D1::RectF (x0, r.top, x1, r.bottom), kIdle);
		if (std::fabs (histRide_[k]) > 0.02f)
			fillRect (D2D1::RectF (x0, std::min (y, y0), x1, std::max (y, y0)), histRide_[k] > 0 ? kUpFill : kDownFill);
	}
	// 範囲
	const float yu = rideToY (r.top, r.bottom, controller_->plain (kParamRangeUp));
	const float yd = rideToY (r.top, r.bottom, -controller_->plain (kParamRangeDown));
	for (float x = r.left; x < r.right; x += 8.0f)
	{
		line (x, yu, std::min (r.right, x + 4.0f), yu, Theme::LabelDim);
		line (x, yd, std::min (r.right, x + 4.0f), yd, Theme::LabelDim);
	}
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);
}

void EditorView::drawMeters (const Layout& l)
{
	wchar_t buf[32];
	const wchar_t* names[3] = {Madoi::tr (L"入力", L"In"), Madoi::tr (L"補正", L"Ride"), Madoi::tr (L"出力", L"Out")};
	for (int i = 0; i < 3; ++i)
	{
		const D2D1_RECT_F a = meterRect (l, i);
		drawText (names[i], a.left - 14.0f, l.levelTop - 18.0f, a.right + 14.0f, l.levelTop - 2.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
		fillRect (a, Theme::MeterBack);
		if (i == 1)
		{
			// 補正量(0 を中心に上下)
			const float y0 = rideToY (a.top, a.bottom, 0.0), y = rideToY (a.top, a.bottom, ride_);
			if (std::fabs (ride_) > 0.02)
				fillRect (D2D1::RectF (a.left, std::min (y, y0), a.right, std::max (y, y0)),
				          ride_ > 0 ? Theme::MeterLow : Theme::Reduction);
			line (a.left - 3.0f, y0, a.right + 3.0f, y0, Theme::ZeroLine);
			for (int db = -24; db <= 24; db += 12)
			{
				const float yy = rideToY (a.top, a.bottom, db);
				line (a.right, yy, a.right + 4.0f, yy, Theme::GridMajor);
			}
			swprintf (buf, 32, L"%+.1f", ride_);
			drawText (buf, a.left - 16.0f, a.bottom + 3.0f, a.right + 16.0f, a.bottom + 19.0f, labelFormat (),
			          DWRITE_TEXT_ALIGNMENT_CENTER, ride_ >= 0 ? Theme::MeterLow : Theme::Reduction);
			continue;
		}
		const double lev = i == 0 ? inLevel_ : outLevel_;
		if (lev > kBottomDb)
			fillRect (D2D1::RectF (a.left, dbToY (a.top, a.bottom, lev), a.right, a.bottom),
			          i == 0 ? D2D1::ColorF (0.62f, 0.58f, 0.88f, 1.0f) : Theme::MeterLow);
		for (int db = 0; db >= kBottomDb; db -= 12)
		{
			const float y = dbToY (a.top, a.bottom, db);
			line (a.right, y, a.right + 4.0f, y, Theme::GridMajor);
		}
		const float yt = dbToY (a.top, a.bottom, target_);
		line (a.left - 3.0f, yt, a.right + 3.0f, yt, Theme::Accent, 2.0f);
		if (i == 0)
		{
			const float ys = dbToY (a.top, a.bottom, controller_->plain (kParamSensitivity));
			line (a.left - 3.0f, ys, a.right + 3.0f, ys, kSens, 1.0f);
		}
		swprintf (buf, 32, L"%.1f", lev > kBottomDb ? lev : kBottomDb);
		drawText (buf, a.left - 16.0f, a.bottom + 3.0f, a.right + 16.0f, a.bottom + 19.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::Label);
	}
}

void EditorView::drawControls (const Layout& l)
{
	fillRect (D2D1::RectF (0.0f, l.ctrlTop, l.panelLeft, l.height), Theme::PanelBackground);
	line (0.0f, l.ctrlTop, l.panelLeft, l.ctrlTop, Theme::GridMajor);
	const float cy = l.ctrlTop + 58.0f;
	for (int i = 0; i < kKnobs; ++i)
	{
		knobs_[i].setCenter (l.left + 4.0f + i * kKnobSpacing, cy);
		knobs_[i].draw (*this, controller_, Theme::Accent);
	}
	// 声の検出ランプとサイドチェーンの状態
	const float x0 = l.left + 4.0f + kKnobs * kKnobSpacing - 20.0f;
	const bool lamp = activeFor_ < 0.25;
	const D2D1_RECT_F lr = D2D1::RectF (x0, l.ctrlTop + 16.0f, x0 + 14.0f, l.ctrlTop + 30.0f);
	fillRect (lr, lamp ? kLampOn : kLampOff);
	drawText (lamp ? Madoi::tr (L"声を検出中(補正を動かしている)", L"Voice detected (riding)") : Madoi::tr (L"声なし(補正を保持)", L"No voice (holding)"), lr.right + 8.0f, lr.top - 2.0f,
	          l.panelLeft - 4.0f, lr.bottom + 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	          lamp ? Theme::Label : Theme::LabelDim);

	wchar_t buf[160];
	const bool external = noExternalFor_ < 0.5;
	const double follow = controller_->plain (kParamMusicFollow);
	const float ty = l.ctrlTop + 44.0f;
	if (external)
	{
		if (music_ > -150.0)
			swprintf (buf, 160, Madoi::tr (L"音楽 %.1f dB → 目標 %.1f dB", L"Music %.1f dB → target %.1f dB"), music_, target_);
		else
			swprintf (buf, 160, Madoi::tr (L"音楽 無音 → 目標 %.1f dB", L"Music silent → target %.1f dB"), target_);
		drawText (buf, x0, ty, l.panelLeft - 4.0f, ty + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
		          Theme::Label);
	}
	else if (follow > 0.0)
		drawText (Madoi::tr (L"サイドチェーンが来ていません(音楽に寄せる設定は効いていません)", L"No sidechain signal (music follow has no effect)"), x0, ty, l.panelLeft - 4.0f, ty + 36.0f,
		          labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::ClipOn);
	else
		drawText (Madoi::tr (L"サイドチェーン: なし", L"Sidechain: none"), x0, ty, l.panelLeft - 4.0f, ty + 18.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	drawText (Madoi::tr (L"目標と感度はグラフの線をドラッグでも変えられます", L"Drag the lines in the graph to change target and sensitivity"), x0, l.ctrlTop + 80.0f, l.panelLeft - 4.0f,
	          l.ctrlTop + 98.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiLeveler プリセット (*.mlev)\0*.mlev\0", L"MadoiLeveler preset (*.mlev)\0*.mlev\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mlev";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiLeveler", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiLeveler", MB_OK | MB_ICONWARNING);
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
		controller_->endEdit (dragParam ());
	drag_ = Drag::None;
}

EditorView::Drag EditorView::lineHit (const Layout& l, float x, float y) const
{
	if (!controller_)
		return Drag::None;
	const D2D1_RECT_F r = levelRect (l);
	const D2D1_RECT_F m = meterRect (l, 0);
	const bool inGraph = inRect (r, x, y);
	const bool inMeter = x >= m.left - 8.0f && x <= m.right + 8.0f && y >= r.top - 6.0f && y <= r.bottom + 6.0f;
	if (!inGraph && !inMeter)
		return Drag::None;
	const float yt = dbToY (r.top, r.bottom, controller_->plain (kParamTarget));
	const float ys = dbToY (r.top, r.bottom, controller_->plain (kParamSensitivity));
	const float dt = std::fabs (y - yt), ds = std::fabs (y - ys);
	if (std::min (dt, ds) > 6.0f)
		return Drag::None;
	return dt <= ds ? Drag::Target : Drag::Sensitivity;
}

void EditorView::dragLine (const Layout& l)
{
	const double db = std::round (yToDb (l.levelTop, l.levelBottom, mouseY_) * 10.0) / 10.0;
	const ParamID id = dragParam ();
	const double n = specOf (id).toNormalized (specOf (id).clamp (db));
	controller_->setParamNormalized (id, n);
	controller_->performEdit (id, n);
}

bool EditorView::onWheelNotches (float notches, bool, bool shift)
{
	const Layout l = computeLayout ();
	if (panel_.wheel (mouseX_, mouseY_, notches, shift, controller_))
		return true;
	if (ParamKnob* k = knobAt (mouseX_, mouseY_))
		return k->wheel (mouseX_, mouseY_, notches, shift, controller_);
	if (controller_ && inRect (levelRect (l), mouseX_, mouseY_))
	{
		controller_->setPlain (kParamTarget, controller_->plain (kParamTarget) + notches * (shift ? 0.1 : 1.0));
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
				dragLine (l);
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
			const Drag d = lineHit (l, mouseX_, mouseY_);
			if (d != Drag::None)
			{
				drag_ = d;
				controller_->beginEdit (dragParam ());
				dragLine (l);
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
				controller_->endEdit (dragParam ());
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
			else
			{
				const Drag d = lineHit (l, mouseX_, mouseY_);
				if (d == Drag::Target)
					controller_->setPlain (kParamTarget, kSpecTarget.def);
				else if (d == Drag::Sensitivity)
					controller_->setPlain (kParamSensitivity, kSpecSensitivity.def);
			}
			return 0;
		}
		case WM_SETCURSOR:
			if (LOWORD (lp) == HTCLIENT)
			{
				const Layout l = computeLayout ();
				LPCWSTR id = IDC_ARROW;
				if (panel_.knobDragging () || panel_.hitKnob (mouseX_, mouseY_) || draggingKnob () ||
				    knobAt (mouseX_, mouseY_) || drag_ != Drag::None || lineHit (l, mouseX_, mouseY_) != Drag::None)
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

} // namespace Leveler
