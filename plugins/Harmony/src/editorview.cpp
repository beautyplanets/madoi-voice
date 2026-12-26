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

namespace Harmony {

namespace {
constexpr float kKnobSpacing = 84.0f;
constexpr float kScalePitch = 68.0f; // スケールのボタンの間隔(右のノブに重ならない幅)
constexpr double kSpan = 14.0; // グラフの縦: 中心 ±14 半音(ハモりが上下に出るので広め)
const D2D1_COLOR_F kInColor = {0.70f, 0.64f, 0.98f, 1.0f};
const D2D1_COLOR_F kOutColor = {0.38f, 0.94f, 0.92f, 1.0f};
const D2D1_COLOR_F kVoice2Color = {0.98f, 0.80f, 0.30f, 1.0f};
const D2D1_COLOR_F kDimColor = {0.45f, 0.48f, 0.55f, 1.0f};
const D2D1_COLOR_F kInScaleLine = {0.70f, 0.80f, 1.00f, 0.22f};
const D2D1_COLOR_F kTonicLine = {1.00f, 0.42f, 0.72f, 0.45f};

const wchar_t* kNoteNames[12] = {L"C", L"C#", L"D", L"D#", L"E", L"F", L"F#", L"G", L"G#", L"A", L"A#", L"B"};
const wchar_t* kScaleNames[kNumScales] = {Madoi::tr (L"半音すべて", L"Chromatic"), Madoi::tr (L"メジャー", L"Major"), Madoi::tr (L"マイナー", L"Minor"), Madoi::tr (L"和声短音階", L"Harm. min")};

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
    // 全体(キーの右)
    {kParamDry, Madoi::tr (L"元の声", L"Dry"), 0.0},
    {kParamFormant, Madoi::tr (L"フォルマント追従", L"Formant follow"), 0.0},
    {kParamHumanize, Madoi::tr (L"人間らしさ", L"Humanize"), 0.0},
    {kParamSensitivity, Madoi::tr (L"感度", L"Sensitivity"), 0.0},
    // ハモり 1・2
    {kParamVoice1, Madoi::tr (L"音程", L"Interval"), 0.0},
    {kParamLevel1, Madoi::tr (L"大きさ", L"Level"), 0.0},
    {kParamPan1, Madoi::tr (L"左右", L"Pan"), 0.5},
    {kParamVoice2, Madoi::tr (L"音程", L"Interval"), 0.0},
    {kParamLevel2, Madoi::tr (L"大きさ", L"Level"), 0.0},
    {kParamPan2, Madoi::tr (L"左右", L"Pan"), 0.5},
    // 全体の 5 つ目
    {kParamWindow, Madoi::tr (L"窓(遅延)", L"Window"), 0.0},
};
const D2D1_COLOR_F kWarnColor = {1.00f, 0.72f, 0.30f, 1.0f};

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
	l.ctrlTop = l.height - 220.0f;
	l.left = 46.0f;
	l.right = std::max (l.left + 40.0f, l.infoLeft - 16.0f);
	l.top = 52.0f;
	l.bottom = std::max (l.top + 40.0f, l.ctrlTop - 14.0f);
	panel_.setBounds (l.panelLeft, l.width, 32.0f, l.height - 28.0f, l.height);
	return l;
}

D2D1_RECT_F EditorView::keyButton (const Layout& l, int k) const
{
	const float x = l.left + 4.0f + k * 34.0f, y = l.ctrlTop + 26.0f;
	return D2D1::RectF (x, y, x + 32.0f, y + 24.0f);
}

D2D1_RECT_F EditorView::scaleButton (const Layout& l, int s) const
{
	const float x = l.left + 4.0f + s * kScalePitch, y = l.ctrlTop + 84.0f;
	return D2D1::RectF (x, y, x + kScalePitch - 3.0f, y + 24.0f);
}

D2D1_RECT_F EditorView::sourceButton (const Layout& l, int s) const
{
	const float x = l.left + 4.0f + kNumScales * kScalePitch + 10.0f + s * 76.0f, y = l.ctrlTop + 84.0f;
	return D2D1::RectF (x, y, x + 73.0f, y + 24.0f);
}

void EditorView::effectiveKey (int& key, int& scale, bool& valid) const
{
	const bool autoSrc = controller_->plain (kParamKeySource) >= 0.5;
	if (!autoSrc)
	{
		key = roundIndex (controller_->plain (kParamKey), 12);
		scale = roundIndex (controller_->plain (kParamScale), kNumScales);
		valid = true;
		return;
	}
	// AutoAdapt: Processor から届いた値(まだ届いていなければ未判定)
	valid = keyKnown_ && keyValid_ && keyFromAuto_;
	key = keyTonic_;
	scale = keyScale_;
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
		const float v1 = s->extra[kExtraVoice1].take ();
		const float v2 = s->extra[kExtraVoice2].take ();
		const float kc = s->extra[kExtraKey].take ();
		// 処理が動いていれば毎ブロック届く(未判定なら 0.5)。届かないフレーム(0)は前の値のまま
		if (kc > 0.0f)
		{
			keyKnown_ = true;
			keyValid_ = kc >= 0.9f;
			keyUnable_ = kc > 0.6f && kc < 0.9f;
			if (keyValid_)
			{
				const int code = static_cast<int> (kc + 0.5f);
				keyFromAuto_ = code > 100;
				const int c = (code > 100 ? code - 100 : code) - 1;
				keyTonic_ = c % 12;
				keyScale_ = std::min (c / 12, kNumScales - 1);
			}
			else
				keyFromAuto_ = true;
		}
		if (in > 0.0f)
		{
			inNote_ = in;
			voiceNote_[0] = v1;
			voiceNote_[1] = v2;
			quietFor_ = 0.0;
			accIn_ = std::max (accIn_, in);
			accV_[0] = std::max (accV_[0], v1);
			accV_[1] = std::max (accV_[1], v2);
			// 縦の中心は、歌っている高さへゆっくり寄せる(はみ出しそうなら速く)
			const double d = in - center_;
			const double k = std::fabs (d) > kSpan * 0.8 ? 4.0 : 0.4;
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
		histV_[0][histPos_] = accV_[0];
		histV_[1][histPos_] = accV_[1];
		histPos_ = (histPos_ + 1) % kHistory;
		accIn_ = accV_[0] = accV_[1] = 0.0f;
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
	int key = 0, scale = kScaleMajor;
	bool keyValid = true;
	effectiveKey (key, scale, keyValid);
	const unsigned mask = keyValid ? scaleMask (scale) : 0xFFFu;
	wchar_t buf[64];
	const int lo = static_cast<int> (std::floor (center_ - kSpan)), hi = static_cast<int> (std::ceil (center_ + kSpan));
	for (int n = lo; n <= hi; ++n)
	{
		const float y = noteToY (l, n);
		if (y < r.top || y > r.bottom)
			continue;
		const int deg = ((n - key) % 12 + 12) % 12;
		const bool in = (mask >> deg) & 1u;
		line (r.left, y, r.right, y, deg == 0 ? kTonicLine : (in ? kInScaleLine : Theme::GridMinor));
		if (in)
		{
			noteName (buf, 64, n);
			drawText (buf, r.left - 42.0f, y - 8.0f, r.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
			          deg == 0 ? Theme::Accent : Theme::LabelDim);
		}
	}
	drawText (Madoi::tr (L"直近 8 秒の音程(紫 = 歌った声、青緑 = ハモり 1、黄 = ハモり 2。横線 = スケールの音、ピンク = 主音)", L"Last 8 s pitch (purple = voice, teal = harmony 1, yellow = harmony 2; lines = scale notes, pink = tonic)"), r.left, r.top - 18.0f,
	          r.right, r.top - 2.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	const float w = (r.right - r.left) / kHistory;
	for (int pass = 0; pass < 3; ++pass)
	{
		const float* h = pass == 0 ? histIn_ : histV_[pass - 1];
		const D2D1_COLOR_F col = pass == 0 ? kInColor : (pass == 1 ? kOutColor : kVoice2Color);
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
	wchar_t buf[96], line2[96];
	const bool singing = quietFor_ < 0.3;
	drawText (Madoi::tr (L"今の音", L"Current note"), x0, l.top, x1, l.top + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	if (singing)
	{
		noteName (buf, 96, static_cast<int> (std::lround (inNote_)));
		drawText (buf, x0, l.top + 20.0f, x1, l.top + 44.0f, readoutFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, kInColor);
		const D2D1_COLOR_F* cols[kVoices] = {&kOutColor, &kVoice2Color};
		for (int k = 0; k < kVoices; ++k)
		{
			const float y = l.top + 54.0f + k * 30.0f;
			if (voiceNote_[k] > 0.0)
			{
				noteName (buf, 96, static_cast<int> (std::lround (voiceNote_[k])));
				swprintf (line2, 96, Madoi::tr (L"ハモり %d: %ls", L"Harmony %d: %ls"), k + 1, buf);
			}
			else
				swprintf (line2, 96, Madoi::tr (L"ハモり %d: ─", L"Harmony %d: ─"), k + 1);
			drawText (line2, x0, y, x1, y + 24.0f, readoutFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, *cols[k]);
		}
	}
	else
		drawText (L"─", x0, l.top + 20.0f, x1, l.top + 44.0f, readoutFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
		          Theme::LabelDim);

	// 今のキーと出所
	{
		int key = 0, scale = kScaleMajor;
		bool valid = true;
		effectiveKey (key, scale, valid);
		const bool autoSrc = controller_->plain (kParamKeySource) >= 0.5;
		const float ky = l.top + 120.0f;
		drawText (autoSrc ? Madoi::tr (L"キー(AutoAdapt から)", L"Key (from AutoAdapt)") : Madoi::tr (L"キー(手動)", L"Key (manual)"), x0, ky,
		          x1, ky + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
		if (valid)
		{
			swprintf (buf, 96, L"%ls %ls", kNoteNames[key], kScaleNames[scale]);
			drawText (buf, x0, ky + 20.0f, x1, ky + 44.0f, readoutFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::Label);
		}
		else
		{
			drawText (keyUnable_ ? Madoi::tr (L"判定不可", L"Cannot decide") : Madoi::tr (L"未判定", L"Not detected"), x0, ky + 20.0f, x1, ky + 44.0f,
			          readoutFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, kWarnColor);
			// 未判定(分析中など)は待てば決まるので、手動は促さない。判定不可のときだけ手動を案内する(AutoAdapt 仕様 v0.8)
			drawText (keyUnable_ ? Madoi::tr (L"ハモりを止めています。\nAutoAdapt で確定するか、下の\n「手動」でキーを選んでください",
			                                  L"Harmony is muted.\nConfirm in AutoAdapt, or pick\na key with \"Manual\" below")
			                     : Madoi::tr (L"キーが決まるまで\nハモりを止めています", L"Harmony is muted\nuntil the key is decided"),
			          x0, ky + 46.0f, x1, ky + 100.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, kWarnColor);
		}
	}
	const double winMs = std::floor (controller_->plain (kParamWindow) + 0.5);
	swprintf (buf, 96, Madoi::tr (L"遅延 %.0f ms(窓)", L"Latency %.0f ms (window)"), winMs);
	drawText (buf, x0, l.bottom - 36.0f, x1, l.bottom - 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	drawText (Madoi::tr (L"検出 70〜1000 Hz", L"Detects 70–1000 Hz"), x0, l.bottom - 18.0f, x1, l.bottom, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
}

void EditorView::drawControls (const Layout& l)
{
	fillRect (D2D1::RectF (0.0f, l.ctrlTop, l.panelLeft, l.height), Theme::PanelBackground);
	line (0.0f, l.ctrlTop, l.panelLeft, l.ctrlTop, Theme::GridMajor);
	const bool autoSrc = controller_->plain (kParamKeySource) >= 0.5;
	int key = 0, scale = kScaleMajor;
	bool keyValid = true;
	effectiveKey (key, scale, keyValid);
	if (!keyValid)
		key = scale = -1; // どのボタンも点けない
	drawText (autoSrc ? Madoi::tr (L"キー(押すと手動に切り替わる)", L"Key (click to switch to manual)") : Madoi::tr (L"キー", L"Key"), keyButton (l, 0).left, l.ctrlTop + 6.0f, keyButton (l, 0).left + 100.0f, l.ctrlTop + 22.0f,
	          labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	for (int k = 0; k < 12; ++k)
		drawButton (*this, keyButton (l, k), kNoteNames[k], k == key);
	drawText (Madoi::tr (L"スケール", L"Scale"), scaleButton (l, 0).left, l.ctrlTop + 64.0f, scaleButton (l, 0).left + 100.0f,
	          l.ctrlTop + 80.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	for (int s = 0; s < kNumScales; ++s)
		drawButton (*this, scaleButton (l, s), kScaleNames[s], s == scale);
	// キーの出所
	drawText (Madoi::tr (L"キーの出所", L"Key source"), sourceButton (l, 0).left, l.ctrlTop + 64.0f, sourceButton (l, 0).left + 160.0f,
	          l.ctrlTop + 80.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	drawButton (*this, sourceButton (l, 0), Madoi::tr (L"手動", L"Manual"), !autoSrc);
	drawButton (*this, sourceButton (l, 1), L"AutoAdapt", autoSrc);
	// 全体のノブ(キーの右)。5 つ目が窓(遅延)
	const float kx = keyButton (l, 11).right + 60.0f;
	const int globals[5] = {0, 1, 2, 3, 10};
	for (int i = 0; i < 5; ++i)
	{
		knobs_[globals[i]].setCenter (kx + i * kKnobSpacing, l.ctrlTop + 60.0f);
		knobs_[globals[i]].draw (*this, controller_, Theme::Accent);
	}
	drawText (Madoi::tr (L"窓を変えると音が一瞬途切れる", L"Changing the window drops audio briefly"), kx + 4 * kKnobSpacing - 60.0f,
	          l.ctrlTop + 104.0f, kx + 4 * kKnobSpacing + 160.0f, l.ctrlTop + 118.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	          Theme::LabelDim);
	if (controller_->plain (kParamDry) <= kDryOffDb)
	{
		const D2D1_POINT_2F c = knobs_[0].center ();
		const float y = c.y + ParamKnob::kRadius + 7.0f;
		fillRect (D2D1::RectF (c.x - 40.0f, y, c.x + 40.0f, y + 18.0f), Theme::PanelBackground);
		drawText (Madoi::tr (L"オフ", L"Off"), c.x - 40.0f, y, c.x + 40.0f, y + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
		          Theme::Label);
	}
	// ハモりごとのノブ
	const float rowY = l.ctrlTop + 160.0f;
	line (0.0f, l.ctrlTop + 118.0f, l.panelLeft, l.ctrlTop + 118.0f, Theme::GridMinor);
	const D2D1_COLOR_F* cols[kVoices] = {&kOutColor, &kVoice2Color};
	for (int k = 0; k < kVoices; ++k)
	{
		const float gx = l.left + 70.0f + k * (3 * kKnobSpacing + 120.0f);
		wchar_t buf[32];
		swprintf (buf, 32, Madoi::tr (L"ハモり %d", L"Harmony %d"), k + 1);
		drawText (buf, gx - 66.0f, rowY - 10.0f, gx - 22.0f, rowY + 10.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          *cols[k]);
		for (int j = 0; j < 3; ++j)
		{
			ParamKnob& kn = knobs_[4 + k * 3 + j];
			kn.setCenter (gx + 20.0f + j * kKnobSpacing, rowY);
			const bool off = j > 0 && controller_->plain (k == 0 ? kParamVoice1 : kParamVoice2) < 0.5;
			kn.draw (*this, controller_, off ? kDimColor : Theme::Accent);
		}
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiHarmony プリセット (*.mhar)\0*.mhar\0", L"MadoiHarmony preset (*.mhar)\0*.mhar\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mhar";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiHarmony", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiHarmony", MB_OK | MB_ICONWARNING);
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
			// キー・スケールのボタンを押したら手動にする(手動が優先。AutoAdapt の判定で上書きしない)
			for (int k = 0; k < 12; ++k)
				if (inRect (keyButton (l, k), mouseX_, mouseY_))
				{
					controller_->setPlain (kParamKey, k);
					controller_->setPlain (kParamKeySource, kKeyManual);
					return 0;
				}
			for (int s = 0; s < kNumScales; ++s)
				if (inRect (scaleButton (l, s), mouseX_, mouseY_))
				{
					controller_->setPlain (kParamScale, s);
					controller_->setPlain (kParamKeySource, kKeyManual);
					return 0;
				}
			for (int s = 0; s < 2; ++s)
				if (inRect (sourceButton (l, s), mouseX_, mouseY_))
				{
					controller_->setPlain (kParamKeySource, s);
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
					if (inRect (keyButton (l, k), mouseX_, mouseY_))
						id = IDC_HAND;
				for (int s = 0; s < kNumScales; ++s)
					if (inRect (scaleButton (l, s), mouseX_, mouseY_))
						id = IDC_HAND;
				for (int s = 0; s < 2; ++s)
					if (inRect (sourceButton (l, s), mouseX_, mouseY_))
						id = IDC_HAND;
				SetCursor (LoadCursorW (nullptr, id));
				return TRUE;
			}
			break;
		default: break;
	}
	return D2DView::handleMessage (msg, wp, lp);
}

} // namespace Harmony
