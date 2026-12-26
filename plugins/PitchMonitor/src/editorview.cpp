// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "editorview.h"
#include "lang.h"

#include "theme.h"
#include "util.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace Madoi;

namespace PitchMonitor {

namespace {
constexpr float kKnobSpacing = 90.0f;
constexpr float kLeftWidth = 270.0f;
constexpr double kSpecLoHz = 40.0, kSpecHiHz = 8000.0;
constexpr double kSpecTopDb = 0.0, kSpecBottomDb = -100.0;
constexpr int kMaxHarmonics = 16;
constexpr double kMinSpan = 12.0; // 音高の流れの縦の範囲(半音)の最小
constexpr double kGapSec = 0.06;  // これより間が空いたら線をつながない

const D2D1_COLOR_F kPitchLine = {1.00f, 0.42f, 0.72f, 1.0f};
const D2D1_COLOR_F kPeakCol = {0.38f, 0.94f, 0.92f, 1.0f};
const D2D1_COLOR_F kHarmCol = {1.00f, 0.42f, 0.72f, 0.28f};
const D2D1_COLOR_F kBlackRow = {0.0f, 0.0f, 0.0f, 0.22f};
const D2D1_COLOR_F kWhiteKey = {0.80f, 0.83f, 0.90f, 1.0f};
const D2D1_COLOR_F kBlackKey = {0.10f, 0.11f, 0.16f, 1.0f};
const D2D1_COLOR_F kGood = {0.20f, 0.78f, 0.72f, 1.0f};
const D2D1_COLOR_F kFair = {0.98f, 0.74f, 0.26f, 1.0f};
const D2D1_COLOR_F kBad = {0.96f, 0.24f, 0.28f, 1.0f};

struct KnobDef
{
	ParamID id;
	const wchar_t* label;
	double origin;
};
const KnobDef kKnobDefs[] = {
    {kParamRefA4, Madoi::tr (L"基準の A4", L"Ref A4"), 0.5},
    {kParamHistory, Madoi::tr (L"流れの長さ", L"History"), 0.0},
    {kParamThreshold, Madoi::tr (L"測る下限", L"Threshold"), 0.0},
    {kParamPeaks, Madoi::tr (L"山の数", L"Peaks"), 0.0},
};

const D2D1_COLOR_F& centsColor (double c)
{
	const double a = std::fabs (c);
	return a < 10.0 ? kGood : (a < 25.0 ? kFair : kBad);
}
} // namespace

EditorView::EditorView (Controller* controller)
: D2DView (kDefaultWidth, kDefaultHeight, kMinWidth, kMinHeight), controller_ (controller)
{
	if (controller_)
		controller_->addRef ();
	for (int i = 0; i < kKnobs; ++i)
		knobs_[i].setup (kKnobDefs[i].id, kKnobDefs[i].label, kKnobDefs[i].origin);
	if (dwFactory_)
	{
		auto make = [this] (float size, ComPtr<IDWriteTextFormat>& out) {
			dwFactory_->CreateTextFormat (L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
			                              DWRITE_FONT_STRETCH_NORMAL, size, L"ja-jp", out.ReleaseAndGetAddressOf ());
			if (out)
			{
				out->SetParagraphAlignment (DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
				out->SetWordWrapping (DWRITE_WORD_WRAPPING_NO_WRAP);
			}
		};
		make (64.0f, bigFormat_);
		make (22.0f, midFormat_);
	}
	analyzer_.prepare (48000.0);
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

bool EditorView::doremi () const
{
	return controller_ && controller_->getParamNormalized (kParamNames) >= 0.5;
}

double EditorView::refA4 () const
{
	return controller_ ? controller_->plain (kParamRefA4) : 440.0;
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
	l.ctrlTop = l.height - 100.0f;
	const float top = 40.0f;
	l.readout = D2D1::RectF (16.0f, top, 16.0f + kLeftWidth, top + 236.0f);
	l.peakList = D2D1::RectF (16.0f, l.readout.bottom + 14.0f, 16.0f + kLeftWidth, l.ctrlTop - 12.0f);
	const float x0 = l.readout.right + 60.0f, x1 = std::max (x0 + 80.0f, l.panelLeft - 20.0f);
	const float avail = l.ctrlTop - 12.0f - top;
	const float histH = std::floor (avail * 0.52f);
	l.hist = D2D1::RectF (x0, top + 16.0f, x1, top + histH);
	l.spec = D2D1::RectF (x0, l.hist.bottom + 40.0f, x1, l.ctrlTop - 12.0f - 40.0f);
	l.keys = D2D1::RectF (x0, l.spec.bottom + 2.0f, x1, l.spec.bottom + 22.0f);
	panel_.setBounds (l.panelLeft, l.width, 32.0f, l.height - 28.0f, l.height);
	return l;
}

//------------------------------------------------------------------------------
// 入力の波形を読んで解析する
//------------------------------------------------------------------------------
void EditorView::readInput (double dt)
{
	SharedState* s = controller_ ? controller_->shared () : nullptr;
	if (!s)
		return;
	const double sr = s->sampleRate.load ();
	if (sr > 0.0 && std::fabs (sr - analyzer_.sampleRate ()) > 0.5)
	{
		analyzer_.prepare (sr);
		started_ = false;
	}
	analyzer_.setThresholdDb (controller_->plain (kParamThreshold));
	const uint64_t wp = s->input.writePos ();
	if (!started_ || wp < readPos_)
	{
		readPos_ = wp;
		started_ = true;
	}
	uint64_t avail = wp - readPos_;
	// 長く止まっていたとき(画面が隠れていた等)は、直近だけを読む
	const uint64_t maxRead = static_cast<uint64_t> (analyzer_.sampleRate () * 0.5);
	if (avail > maxRead)
	{
		readPos_ = wp - maxRead;
		avail = maxRead;
	}
	frozen_ = controller_->getParamNormalized (kParamFreeze) >= 0.5;
	if (frozen_)
	{
		readPos_ = wp; // 読み捨てる
		return;
	}
	now_ += dt;
	if (avail > 0)
	{
		buf_.resize (static_cast<size_t> (avail));
		if (s->input.read (wp, buf_.data (), static_cast<uint32_t> (avail)))
			analyzer_.feed (buf_.data (), static_cast<int> (avail), now_);
		readPos_ = wp;
	}
	analyzer_.updateSpectrum (dt, static_cast<int> (controller_->plain (kParamPeaks) + 0.5));
}

void EditorView::onFrame (double dt)
{
	computeLayout ();
	SharedState* s = controller_ ? controller_->shared () : nullptr;
	panel_.update (dt, s, controller_ && controller_->clipAutoClear ());
	readInput (dt);
	if (frozen_)
		return;

	if (analyzer_.voiced ())
	{
		const NoteInfo n = noteOf (analyzer_.hz (), refA4 ());
		shownCents_ += (n.cents - shownCents_) * std::min (1.0, dt * 15.0);
	}

	// 音高の流れの縦の範囲: 見えている声の音高の最低〜最高 ± 3 半音(最小 1 オクターブ)
	const double span = controller_ ? controller_->plain (kParamHistory) : 10.0;
	double lo = 1e9, hi = -1e9;
	for (int i = analyzer_.historyCount () - 1; i >= 0; --i)
	{
		const Analyzer::Point& p = analyzer_.history (i);
		if (now_ - p.t > span)
			break;
		if (p.hz > 0.0f)
		{
			const double m = noteOf (p.hz, refA4 ()).midi;
			lo = std::min (lo, m);
			hi = std::max (hi, m);
		}
	}
	if (lo <= hi)
	{
		double tLo = std::floor (lo) - 3.0, tHi = std::ceil (hi) + 3.0;
		if (tHi - tLo < kMinSpan)
		{
			const double c = 0.5 * (tLo + tHi);
			tLo = c - kMinSpan * 0.5;
			tHi = c + kMinSpan * 0.5;
		}
		const double k = std::min (1.0, dt * 3.0);
		rangeLo_ += (tLo - rangeLo_) * k;
		rangeHi_ += (tHi - rangeHi_) * k;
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
		drawButton (*this, namesButton (), doremi () ? Madoi::tr (L"表記: ドレミ", L"Names: Do Re Mi") : Madoi::tr (L"表記: C D E", L"Names: C D E"), false);
		drawButton (*this, freezeButton (), Madoi::tr (L"一時停止", L"Pause"), frozen_);
		drawReadout (l);
		drawPeakList (l);
		drawHistory (l);
		drawSpectrum (l);
		drawControls (l);
	}
	panel_.draw (*this, controller_ ? controller_->outputGainDb () : 0.0);
}

void EditorView::drawReadout (const Layout& l)
{
	const D2D1_RECT_F& r = l.readout;
	fillRect (r, Theme::PlotBottom);
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);
	const bool voiced = analyzer_.voiced ();
	const double hz = voiced ? analyzer_.hz () : analyzer_.lastVoicedHz ();
	wchar_t buf[96];
	drawText (voiced ? Madoi::tr (L"今の音", L"Current note") : Madoi::tr (L"今の音(声なし。最後の音)", L"Current note (no voice; last note)"), r.left + 10.0f, r.top + 4.0f, r.right - 10.0f,
	          r.top + 22.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	if (hz <= 0.0)
	{
		drawText (L"―", r.left, r.top + 30.0f, r.right, r.top + 110.0f, bigFormat_.Get (), DWRITE_TEXT_ALIGNMENT_CENTER,
		          Theme::LabelDim);
		return;
	}
	const NoteInfo n = noteOf (hz, refA4 ());
	const D2D1_COLOR_F& main = voiced ? Theme::Label : Theme::LabelDim;
	noteName (buf, 96, n.nearest, doremi ());
	drawText (buf, r.left, r.top + 30.0f, r.right, r.top + 110.0f, bigFormat_.Get (), DWRITE_TEXT_ALIGNMENT_CENTER, main);
	// もう一方の表記も小さく
	wchar_t other[32];
	noteName (other, 32, n.nearest, !doremi ());
	swprintf (buf, 96, L"%ls   %.1f Hz", other, hz);
	drawText (buf, r.left, r.top + 112.0f, r.right, r.top + 140.0f, midFormat_.Get (), DWRITE_TEXT_ALIGNMENT_CENTER,
	          main);

	// セントのずれ(-50〜+50)
	const double cents = voiced ? shownCents_ : n.cents;
	const float mx0 = r.left + 20.0f, mx1 = r.right - 20.0f, my0 = r.top + 156.0f, my1 = r.top + 176.0f;
	fillRect (D2D1::RectF (mx0, my0, mx1, my1), Theme::MeterBack);
	auto cx = [&] (double c) { return mx0 + static_cast<float> ((c + 50.0) / 100.0) * (mx1 - mx0); };
	D2D1_COLOR_F zone = kGood;
	zone.a = 0.25f;
	fillRect (D2D1::RectF (cx (-10.0), my0, cx (10.0), my1), zone);
	for (int c = -50; c <= 50; c += 10)
		line (cx (c), c == 0 ? my0 - 4.0f : my1 - 5.0f, cx (c), my1, c == 0 ? Theme::Label : Theme::GridMajor);
	const float nx = cx (std::clamp (cents, -50.0, 50.0));
	D2D1_COLOR_F needle = centsColor (cents);
	if (!voiced)
		needle.a = 0.4f;
	fillRect (D2D1::RectF (nx - 2.0f, my0 - 3.0f, nx + 2.0f, my1 + 3.0f), needle);
	drawText (L"-50", mx0 - 18.0f, my1 + 2.0f, mx0 + 18.0f, my1 + 16.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
	          Theme::LabelDim);
	drawText (L"+50", mx1 - 18.0f, my1 + 2.0f, mx1 + 18.0f, my1 + 16.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
	          Theme::LabelDim);
	const wchar_t* sideText = std::fabs (cents) < 5.0 ? Madoi::tr (L"ちょうど", L"in tune") : (cents > 0.0 ? Madoi::tr (L"高め", L"sharp") : Madoi::tr (L"低め", L"flat"));
	swprintf (buf, 96, Madoi::tr (L"%+.0f セント(%ls)", L"%+.0f cents (%ls)"), cents, sideText);
	drawText (buf, r.left, my1 + 14.0f, r.right, my1 + 38.0f, readoutFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
	          voiced ? centsColor (cents) : Theme::LabelDim);
	if (analyzer_.levelDb () > -150.0)
		swprintf (buf, 96, Madoi::tr (L"入力 %.0f dBFS   基準 A4 = %.1f Hz", L"Input %.0f dBFS   A4 = %.1f Hz"), analyzer_.levelDb (), refA4 ());
	else
		swprintf (buf, 96, Madoi::tr (L"基準 A4 = %.1f Hz", L"A4 = %.1f Hz"), refA4 ());
	drawText (buf, r.left + 10.0f, r.bottom - 20.0f, r.right - 10.0f, r.bottom - 4.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
}

void EditorView::drawPeakList (const Layout& l)
{
	const D2D1_RECT_F& r = l.peakList;
	if (r.bottom - r.top < 40.0f)
		return;
	fillRect (r, Theme::PlotBottom);
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);
	drawText (Madoi::tr (L"スペクトルの強い山", L"Strongest spectral peaks"), r.left + 10.0f, r.top + 4.0f, r.right - 10.0f, r.top + 22.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	const auto& peaks = analyzer_.peaks ();
	const double f0 = analyzer_.voiced () ? analyzer_.hz () : 0.0;
	float y = r.top + 26.0f;
	wchar_t buf[128], nm[32];
	if (peaks.empty ())
		drawText (L"―", r.left + 10.0f, y, r.right - 10.0f, y + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
		          Theme::LabelDim);
	for (size_t i = 0; i < peaks.size () && y + 18.0f <= r.bottom - 4.0f; ++i, y += 20.0f)
	{
		const Analyzer::Peak& p = peaks[i];
		const NoteInfo n = noteOf (p.hz, refA4 ());
		noteName (nm, 32, n.nearest, doremi ());
		wchar_t harm[24] = L"";
		if (f0 > 0.0)
		{
			const int h = static_cast<int> (p.hz / f0 + 0.5);
			if (h >= 1 && h <= kMaxHarmonics && std::fabs (p.hz - h * f0) < f0 * 0.03)
				swprintf (harm, 24, h == 1 ? Madoi::tr (L"基音", L"fundamental") : Madoi::tr (L"%d 倍音", L"harmonic %d"), h);
		}
		swprintf (buf, 128, L"%7.1f Hz", p.hz);
		drawText (buf, r.left + 6.0f, y, r.left + 88.0f, y + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          kPeakCol);
		swprintf (buf, 128, L"%ls %+.0f¢", nm, n.cents);
		drawText (buf, r.left + 96.0f, y, r.left + 178.0f, y + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
		          Theme::Label);
		swprintf (buf, 128, L"%.0f dB  %ls", p.db, harm);
		drawText (buf, r.left + 178.0f, y, r.right - 6.0f, y + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
		          Theme::LabelDim);
	}
}

void EditorView::drawHistory (const Layout& l)
{
	const D2D1_RECT_F& r = l.hist;
	fillRect (r, Theme::PlotBottom);
	const double span = controller_->plain (kParamHistory);
	const double lo = rangeLo_, hi = rangeHi_;
	auto my = [&] (double midi) { return r.bottom - static_cast<float> ((midi - lo) / (hi - lo)) * (r.bottom - r.top); };
	auto tx = [&] (double t) { return r.right - static_cast<float> ((now_ - t) / span) * (r.right - r.left); };
	wchar_t buf[64];
	drawText (Madoi::tr (L"音高の流れ(右が今)", L"Pitch history (right = now)"), r.left, r.top - 18.0f, r.right, r.top - 2.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	// 半音ごとの段(黒鍵の段は暗く)
	const float rowH = (r.bottom - r.top) / static_cast<float> (hi - lo);
	for (int m = static_cast<int> (std::floor (lo)); m <= static_cast<int> (std::ceil (hi)); ++m)
	{
		const float y0 = my (m + 0.5), y1 = my (m - 0.5);
		if (isBlackKey (m))
			fillRect (D2D1::RectF (r.left, y0, r.right, y1), kBlackRow);
		const int pc = ((m % 12) + 12) % 12;
		if (pc == 0 || pc == 5)
			line (r.left, y1, r.right, y1, pc == 0 ? Theme::GridMajor : Theme::GridMinor);
	}
	for (int s = 0; s <= static_cast<int> (span); s += (span > 12.0 ? 5 : (span > 5.0 ? 2 : 1)))
	{
		const float x = r.right - static_cast<float> (s / span) * (r.right - r.left);
		line (x, r.top, x, r.bottom, Theme::GridMinor);
	}
	// 音高の線
	std::vector<D2D1_POINT_2F> seg;
	double lastT = -1e9;
	auto flush = [&] () {
		if (seg.size () >= 2)
			strokePolyline (seg, kPitchLine, 2.0f);
		else if (seg.size () == 1)
			fillRect (D2D1::RectF (seg[0].x - 1.5f, seg[0].y - 1.5f, seg[0].x + 1.5f, seg[0].y + 1.5f), kPitchLine);
		seg.clear ();
	};
	const int count = analyzer_.historyCount ();
	int first = count;
	while (first > 0 && now_ - analyzer_.history (first - 1).t <= span + 0.1)
		--first;
	for (int i = first; i < count; ++i)
	{
		const Analyzer::Point& p = analyzer_.history (i);
		if (p.hz <= 0.0f || p.t - lastT > kGapSec)
			flush ();
		if (p.hz > 0.0f)
		{
			seg.push_back (D2D1::Point2F (tx (p.t), my (noteOf (p.hz, refA4 ()).midi)));
			lastT = p.t;
		}
	}
	flush ();
	// 今の点
	if (analyzer_.voiced ())
	{
		const float y = my (noteOf (analyzer_.hz (), refA4 ()).midi);
		fillRect (D2D1::RectF (r.right - 6.0f, y - 4.0f, r.right, y + 4.0f), centsColor (shownCents_));
	}
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);

	// 左の音名(段が狭いときは C と F … と間引く)
	for (int m = static_cast<int> (std::ceil (lo)); m <= static_cast<int> (std::floor (hi)); ++m)
	{
		const int pc = ((m % 12) + 12) % 12;
		const bool show = rowH >= 13.0f ? !isBlackKey (m) || rowH >= 20.0f : (pc == 0 || (rowH >= 7.0f && pc == 7));
		if (!show)
			continue;
		noteName (buf, 64, m, doremi ());
		const float y = my (m);
		drawText (buf, r.left - 56.0f, y - 8.0f, r.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          pc == 0 ? Theme::Label : Theme::LabelDim);
	}
	swprintf (buf, 64, Madoi::tr (L"%.0f 秒", L"%.0f s"), span);
	drawText (buf, r.left, r.bottom + 2.0f, r.left + 80.0f, r.bottom + 18.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	drawText (frozen_ ? Madoi::tr (L"一時停止中", L"Paused") : Madoi::tr (L"今", L"Now"), r.right - 80.0f, r.bottom + 2.0f, r.right, r.bottom + 18.0f,
	          labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING, frozen_ ? Theme::Accent : Theme::LabelDim);
}

void EditorView::drawSpectrum (const Layout& l)
{
	const D2D1_RECT_F& r = l.spec;
	fillRect (r, Theme::PlotBottom);
	auto fx = [&] (double hz) {
		const double t = std::log (hz / kSpecLoHz) / std::log (kSpecHiHz / kSpecLoHz);
		return r.left + static_cast<float> (t) * (r.right - r.left);
	};
	auto dy = [&] (double db) {
		return r.top + static_cast<float> (std::clamp ((kSpecTopDb - db) / (kSpecTopDb - kSpecBottomDb), 0.0, 1.0)) *
		                   (r.bottom - r.top);
	};
	wchar_t buf[64];
	drawText (Madoi::tr (L"スペクトル(水色の印 = 強い山、桃色の線 = 声の倍音の位置)", L"Spectrum (cyan marks = peaks, pink lines = voice harmonics)"), r.left, r.top - 18.0f, r.right, r.top - 2.0f,
	          labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	for (int db = 0; db >= kSpecBottomDb; db -= 20)
	{
		const float y = dy (db);
		line (r.left, y, r.right, y, Theme::GridMinor);
		swprintf (buf, 64, L"%d", db);
		drawText (buf, r.left - 40.0f, y - 8.0f, r.left - 6.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING,
		          Theme::LabelDim);
	}
	for (double hz : {50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0})
		line (fx (hz), r.top, fx (hz), r.bottom, Theme::GridMinor);

	rt_->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);
	// 声の倍音の位置
	if (analyzer_.voiced ())
		for (int h = 1; h <= kMaxHarmonics; ++h)
		{
			const double f = analyzer_.hz () * h;
			if (f > kSpecHiHz)
				break;
			line (fx (f), r.top, fx (f), r.bottom, kHarmCol, h == 1 ? 2.0f : 1.0f);
		}
	// スペクトル(1 画素に 1 点。その画素の範囲の最大)
	std::vector<D2D1_POINT_2F> pts;
	const int bins = analyzer_.binCount ();
	const double binHz = analyzer_.binHz ();
	const int px = static_cast<int> (r.right - r.left);
	for (int x = 0; x <= px; ++x)
	{
		const double f0 = kSpecLoHz * std::pow (kSpecHiHz / kSpecLoHz, x / static_cast<double> (px));
		const double f1 = kSpecLoHz * std::pow (kSpecHiHz / kSpecLoHz, (x + 1) / static_cast<double> (px));
		int b0 = static_cast<int> (f0 / binHz), b1 = static_cast<int> (f1 / binHz);
		b0 = std::clamp (b0, 0, bins - 1);
		b1 = std::clamp (std::max (b1, b0), 0, bins - 1);
		float m = -200.0f;
		for (int b = b0; b <= b1; ++b)
			m = std::max (m, analyzer_.binDb (b));
		pts.push_back (D2D1::Point2F (r.left + x, dy (m)));
	}
	brush ()->SetColor (Theme::SpecBottom);
	fillUnder (pts, r.bottom, brush ());
	strokePolyline (pts, Theme::SpecLine, 1.2f);
	// 強い山
	wchar_t nm[32];
	for (const Analyzer::Peak& p : analyzer_.peaks ())
	{
		if (p.hz < kSpecLoHz || p.hz > kSpecHiHz)
			continue;
		const float x = fx (p.hz), y = dy (p.db);
		fillRect (D2D1::RectF (x - 3.0f, y - 3.0f, x + 3.0f, y + 3.0f), kPeakCol);
		noteName (nm, 32, noteOf (p.hz, refA4 ()).nearest, doremi ());
		const float ty = std::max (r.top + 2.0f, y - 20.0f);
		drawText (nm, x - 30.0f, ty, x + 30.0f, ty + 16.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER, Theme::Label);
	}
	rt_->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);

	// 鍵盤(横は周波数と同じ。1 半音ずつ)
	const D2D1_RECT_F& k = l.keys;
	const double ref = refA4 ();
	const int mLo = static_cast<int> (std::ceil (noteOf (kSpecLoHz, ref).midi));
	const int mHi = static_cast<int> (std::floor (noteOf (kSpecHiHz, ref).midi));
	const int cur = analyzer_.voiced () ? noteOf (analyzer_.hz (), ref).nearest : -1000;
	auto keyX = [&] (double midi) { return fx (ref * std::pow (2.0, (midi - 69.0) / 12.0)); };
	for (int m = mLo; m <= mHi; ++m)
	{
		const float x0 = std::max (k.left, keyX (m - 0.5)), x1 = std::min (k.right, keyX (m + 0.5));
		const bool black = isBlackKey (m);
		D2D1_COLOR_F c = black ? kBlackKey : kWhiteKey;
		bool peak = false;
		for (const Analyzer::Peak& p : analyzer_.peaks ())
			if (noteOf (p.hz, ref).nearest == m)
				peak = true;
		if (m == cur)
			c = kPitchLine;
		else if (peak)
			c = kPeakCol;
		fillRect (D2D1::RectF (x0 + 0.5f, k.top, x1 - 0.5f, black ? k.top + (k.bottom - k.top) * 0.62f : k.bottom), c);
		if (((m % 12) + 12) % 12 == 0)
		{
			noteName (buf, 64, m, doremi ());
			drawText (buf, x0 - 20.0f, k.bottom + 1.0f, x0 + 30.0f, k.bottom + 16.0f, labelFormat (),
			          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
		}
	}
	for (double hz : {50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0})
	{
		formatFreq (buf, 64, hz);
		drawText (buf, fx (hz) - 30.0f, r.top + 2.0f, fx (hz) + 30.0f, r.top + 16.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	}
}

void EditorView::drawControls (const Layout& l)
{
	fillRect (D2D1::RectF (0.0f, l.ctrlTop, l.panelLeft, l.height), Theme::PanelBackground);
	line (0.0f, l.ctrlTop, l.panelLeft, l.ctrlTop, Theme::GridMajor);
	const float cy = l.ctrlTop + 48.0f;
	for (int i = 0; i < kKnobs; ++i)
	{
		knobs_[i].setCenter (60.0f + i * kKnobSpacing, cy);
		knobs_[i].draw (*this, controller_, Theme::Accent);
	}
	const float tx = 60.0f + kKnobs * kKnobSpacing;
	drawText (Madoi::tr (L"音高は 70Hz〜1kHz(声の範囲)で測る。測る下限より小さい音は測らない", L"Pitch is measured at 70 Hz–1 kHz (voice range), not below the threshold"), tx, l.ctrlTop + 22.0f,
	          l.panelLeft - 12.0f, l.ctrlTop + 40.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	drawText (Madoi::tr (L"スペクトルの山は 40Hz〜8kHz(楽器やゲーム音にも使える)。音は変えない", L"Spectral peaks 40 Hz–8 kHz (works for instruments and game audio too). Audio is unchanged"), tx, l.ctrlTop + 42.0f,
	          l.panelLeft - 12.0f, l.ctrlTop + 60.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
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
			if (inRect (namesButton (), mouseX_, mouseY_))
			{
				editParam (controller_, kParamNames, doremi () ? 0.0 : 1.0);
				return 0;
			}
			if (inRect (freezeButton (), mouseX_, mouseY_))
			{
				const bool on = controller_->getParamNormalized (kParamFreeze) >= 0.5;
				editParam (controller_, kParamFreeze, on ? 0.0 : 1.0);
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
				else if (inRect (namesButton (), mouseX_, mouseY_) || inRect (freezeButton (), mouseX_, mouseY_))
					id = IDC_HAND;
				SetCursor (LoadCursorW (nullptr, id));
				return TRUE;
			}
			break;
		default: break;
	}
	return D2DView::handleMessage (msg, wp, lp);
}

} // namespace PitchMonitor
