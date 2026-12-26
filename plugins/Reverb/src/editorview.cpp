// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "editorview.h"
#include "duckingui.h"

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

namespace Reverb {

namespace {
constexpr float kKnobSpacing = 86.0f;
constexpr double kSound = 343.0;
// 波紋の図: 中心からの距離 = 時間(対数に近い目盛り。設定を変えても目盛りは動かない)
constexpr double kMapKneeMs = 15.0;    // これより短い時間はほぼ均等、長い時間は詰めて並べる
constexpr double kMapMaxMs = 20000.0;  // 図の外周
constexpr float kMapInner = 30.0f;     // 0ms の半径(顔の外側)
constexpr double kMapAngle = 1.15;     // 上下に開く角度(ラジアン)
constexpr double kMapLowHz = 80.0, kMapHighHz = 12000.0; // 残響の縁の下端と上端の音の高さ
constexpr int kMapPoints = 32;
const D2D1_COLOR_F kDirectColor = Theme::Label;     // 原音
const D2D1_COLOR_F kEarlyColor = Theme::CurveLine;  // 初期反射
const D2D1_COLOR_F kReverbColor = Theme::SpecLine;  // 残響
const D2D1_COLOR_F kRoomColor = Theme::Band;        // 部屋の大きさの印
const D2D1_COLOR_F kDistColor = Theme::Response;    // 距離の印

enum MenuId : UINT
{
	kMenuBuiltin = 1000,
	kMenuUser = 2000,
	kMenuSave = 3000,
	kMenuLoad,
	kMenuOpenFolder,
};

// ノブの並び(部屋 7、音色 8、ゲイン 3、ダッキング 3)
struct KnobDef
{
	ParamID id;
	const wchar_t* label;
	double origin;
};
const KnobDef kKnobDefs[] = {
    {kParamRoomSize, Madoi::tr (L"部屋の大きさ", L"Room size"), 0.0}, {kParamDistance, Madoi::tr (L"距離", L"Distance"), 0.0},      {kParamDimension, Madoi::tr (L"反射の広がり", L"Early spread"), 0.0},
    {kParamBalance, Madoi::tr (L"バランス", L"Balance"), 0.5},      {kParamDecay, Madoi::tr (L"残響時間", L"Decay time"), 0.0},     {kParamPreDelay, Madoi::tr (L"プリディレイ", L"Pre-delay"), 0.0},
    {kParamDensity, Madoi::tr (L"密度", L"Density"), 0.0},
    {kParamErLowCut, Madoi::tr (L"反射の低域カット", L"Early HPF"), 0.0}, {kParamRevShelf, Madoi::tr (L"残響の高域", L"Tail highs"), 1.0}, {kParamErAbsorb, Madoi::tr (L"反射の高域吸収", L"Early damping"), 1.0},
    {kParamHiFreq, Madoi::tr (L"高域の周波数", L"HF freq"), 0.0},   {kParamLfFreq, Madoi::tr (L"低域の境目", L"Low crossover"), 0.0},  {kParamLfRatio, Madoi::tr (L"低域の残響倍率", L"Low decay ×"), 0.0},
    {kParamHfRatio, Madoi::tr (L"高域の残響倍率", L"High decay ×"), 0.0}, {kParamHfFreq, Madoi::tr (L"高域の境目", L"High crossover"), 0.0},
    {kParamDirectGain, Madoi::tr (L"原音", L"Dry"), 0.8},       {kParamEarlyGain, Madoi::tr (L"初期反射", L"Early"), 0.8}, {kParamReverbGain, Madoi::tr (L"残響", L"Reverb"), 0.8},
    {kParamDuckAmount, Madoi::tr (L"量", L"Amount"), 0.0},      {kParamDuckSens, Madoi::tr (L"敏感さ", L"Sensitivity"), 0.0}, {kParamDuckRelease, Madoi::tr (L"戻り", L"Release"), 0.0},
};
const ParamID kPartSwitch[3] = {kParamDirectOn, kParamEarlyOn, kParamReverbOn};
const wchar_t* kPartName[3] = {Madoi::tr (L"原音", L"Dry"), Madoi::tr (L"初期反射", L"Early"), Madoi::tr (L"残響", L"Reverb")};

Params paramsOf (Controller* c)
{
	Params p;
	p.roomSize = c->plain (kParamRoomSize);
	p.distance = c->plain (kParamDistance);
	p.dimension = c->plain (kParamDimension);
	p.link = c->on (kParamLink);
	p.balance = c->plain (kParamBalance);
	p.decay = c->plain (kParamDecay);
	p.preDelay = c->plain (kParamPreDelay);
	p.density = c->plain (kParamDensity);
	p.lfFreq = c->plain (kParamLfFreq);
	p.lfRatio = c->plain (kParamLfRatio);
	p.hfRatio = c->plain (kParamHfRatio);
	p.hfFreq = c->plain (kParamHfFreq);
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
	l.mixLeft = l.panelLeft - 230.0f;
	l.left = 44.0f;
	l.top = 50.0f;
	l.ctrlTop = l.height - 222.0f - kDuckStripHeight; // いちばん下はダッキングの段
	l.map = D2D1::RectF (8.0f, 36.0f, l.mixLeft - 16.0f, l.ctrlTop - 8.0f);
	l.cx = l.map.left + 40.0f;
	l.cy = (l.map.top + l.map.bottom) * 0.5f;
	l.radius = std::max (100.0f, l.map.right - l.cx - 10.0f);
	panel_.setBounds (l.panelLeft, l.width, 32.0f, l.height - 28.0f, l.height);
	return l;
}

// 中心からの距離(半径)と時間の変換
float EditorView::timeToRadius (const Layout& l, double ms) const
{
	const double t = std::log1p (std::clamp (ms, 0.0, kMapMaxMs) / kMapKneeMs) / std::log1p (kMapMaxMs / kMapKneeMs);
	return kMapInner + static_cast<float> (t) * (l.radius - kMapInner);
}

double EditorView::radiusToTime (const Layout& l, float radius) const
{
	const double t = std::clamp ((radius - kMapInner) / (l.radius - kMapInner), 0.0f, 1.0f);
	return kMapKneeMs * std::expm1 (t * std::log1p (kMapMaxMs / kMapKneeMs));
}

// 半径 radius の弧が、図の上下の端から margin 内側に収まる角度
double EditorView::visibleAngle (const Layout& l, float radius, float margin) const
{
	const double h = (l.map.bottom - l.map.top) * 0.5 - margin;
	return std::min (kMapAngle, std::asin (std::clamp (h / std::max (1.0f, radius), 0.0, 1.0)));
}

D2D1_RECT_F EditorView::presetRect () const
{
	return D2D1::RectF (44.0f, 6.0f, 344.0f, 28.0f);
}

D2D1_RECT_F EditorView::linkRect () const
{
	const Layout l = computeLayout ();
	const float x = l.left + 20.0f + 7 * kKnobSpacing;
	return D2D1::RectF (x - 34.0f, l.ctrlTop + 50.0f, x + 34.0f, l.ctrlTop + 74.0f);
}

D2D1_RECT_F EditorView::partRect (const Layout& l, int part) const
{
	const float cx = l.mixLeft + 40.0f + part * 75.0f;
	return D2D1::RectF (cx - 32.0f, l.top, cx + 32.0f, l.top + 24.0f);
}

void EditorView::onFrame (double dt)
{
	computeLayout ();
	SharedState* s = controller_ ? controller_->shared () : nullptr;
	panel_.update (dt, s, controller_ && controller_->clipAutoClear ());
	if (s)
	{
		const float d = s->extra[kExtraDuck].take ();
		singing_ = s->extra[kExtraSinging].take () >= 0.5f;
		if (singing_)
			ripple_ = std::fmod (ripple_ + dt * 0.35, 1.0); // 声が出ている間だけ波紋が広がる
		// 上がるときはすぐ、戻るときはなめらかに
		duckDb_ = d > duckDb_ ? d : duckDb_ + (d - duckDb_) * static_cast<float> (std::min (1.0, dt * 8.0));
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
		// プリセット
		wchar_t buf[200];
		swprintf (buf, 200, Madoi::tr (L"プリセット: %ls  ▼", L"Preset: %ls  ▼"), controller_->presetDisplayName ().c_str ());
		drawButton (*this, presetRect (), buf, false);

		drawMap (l);
		drawMixer (l);

		fillRect (D2D1::RectF (0.0f, l.ctrlTop, l.mixLeft - 8.0f, l.height), Theme::PanelBackground);
		line (0.0f, l.ctrlTop, l.mixLeft - 8.0f, l.ctrlTop, Theme::GridMajor);
		for (int i = 0; i < 15; ++i)
		{
			const int row = i < 7 ? 0 : 1, col = i < 7 ? i : i - 7;
			knobs_[i].setCenter (l.left + 20.0f + col * kKnobSpacing, l.ctrlTop + 58.0f + row * 100.0f);
			knobs_[i].draw (*this, controller_, knobEnabled (knobs_[i]) ? Theme::Accent : Theme::KnobTrack);
		}
		// Link オンのとき、プリディレイは自動(計算した値を灰色で)
		if (controller_->on (kParamLink))
		{
			const D2D1_POINT_2F c = knobs_[5].center ();
			const float y = c.y + ParamKnob::kRadius + 7.0f;
			fillRect (D2D1::RectF (c.x - 45.0f, y, c.x + 45.0f, y + 18.0f), Theme::PanelBackground);
			swprintf (buf, 200, Madoi::tr (L"%.1f ms(自動)", L"%.1f ms (auto)"), RoomModel::build (paramsOf (controller_)).preDelayMs);
			drawText (buf, c.x - 45.0f, y, c.x + 45.0f, y + 18.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
			          Theme::LabelDim);
		}
		drawButton (*this, linkRect (), controller_->on (kParamLink) ? Madoi::tr (L"Link オン", L"Link on") : Madoi::tr (L"Link オフ", L"Link off"),
		            controller_->on (kParamLink));
		drawText (Madoi::tr (L"部屋", L"Room"), 6.0f, l.ctrlTop + 4.0f, 44.0f, l.ctrlTop + 20.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
		drawText (Madoi::tr (L"音色", L"Tone"), 6.0f, l.ctrlTop + 104.0f, 44.0f, l.ctrlTop + 120.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
		// ダッキング(いちばん下の段。Delay と同じ配置)
		ParamKnob* dk[3] = {&knobs_[18], &knobs_[19], &knobs_[20]};
		drawDuckingStrip (*this, D2D1::RectF (0.0f, l.height - kDuckStripHeight, l.panelLeft, l.height), dk, controller_, duckDb_,
		                  singing_, controller_->plain (kParamDuckAmount) > 0.05);
	}
	panel_.draw (*this, controller_ ? controller_->outputGainDb () : 0.0);
}

// 猫の耳のついた顔(声の出どころ)。声が出ている間は口を開ける
void EditorView::drawFace (float x, float y, float size, const D2D1_COLOR_F& color)
{
	const D2D1_POINT_2F ears[2][3] = {
	    {{x - size, y - size * 0.1f}, {x - size * 0.92f, y - size * 1.3f}, {x - size * 0.2f, y - size * 0.8f}},
	    {{x + size, y - size * 0.1f}, {x + size * 0.92f, y - size * 1.3f}, {x + size * 0.2f, y - size * 0.8f}}};
	for (const auto& e : ears)
		fillPolygon ({e[0], e[1], e[2]}, color);
	brush ()->SetColor (color);
	rt ()->FillEllipse (D2D1::Ellipse (D2D1::Point2F (x, y), size, size * 0.94f), brush ());
	brush ()->SetColor (Theme::AccentText);
	for (float side : {-1.0f, 1.0f})
		rt ()->FillEllipse (D2D1::Ellipse (D2D1::Point2F (x + side * size * 0.38f, y - size * 0.05f), size * 0.12f, size * 0.15f), brush ());
	rt ()->FillEllipse (D2D1::Ellipse (D2D1::Point2F (x, y + size * 0.42f), size * 0.18f, size * (singing_ ? 0.26f : 0.07f)), brush ());
}

void EditorView::fillPolygon (const std::vector<D2D1_POINT_2F>& pts, const D2D1_COLOR_F& color)
{
	ComPtr<ID2D1PathGeometry> geo;
	ComPtr<ID2D1GeometrySink> sink;
	if (pts.size () < 3 || FAILED (d2d ()->CreatePathGeometry (&geo)) || FAILED (geo->Open (&sink)))
		return;
	sink->BeginFigure (pts[0], D2D1_FIGURE_BEGIN_FILLED);
	sink->AddLines (pts.data () + 1, static_cast<UINT32> (pts.size () - 1));
	sink->EndFigure (D2D1_FIGURE_END_CLOSED);
	if (FAILED (sink->Close ()))
		return;
	brush ()->SetColor (color);
	rt ()->FillGeometry (geo.Get (), brush ());
}

void EditorView::drawArc (const Layout& l, float radius, double angle, const D2D1_COLOR_F& color, float width, bool dashed)
{
	const int n = dashed ? std::max (8, static_cast<int> (radius * angle / 4.0)) : 48;
	std::vector<D2D1_POINT_2F> pts;
	for (int i = 0; i <= n; ++i)
	{
		const double a = angle * (2.0 * i / n - 1.0);
		pts.push_back (D2D1::Point2F (l.cx + radius * static_cast<float> (std::cos (a)), l.cy + radius * static_cast<float> (std::sin (a))));
	}
	if (!dashed)
		strokePolyline (pts, color, width);
	else
		for (int i = 0; i + 1 <= n; i += 2)
			line (pts[i].x, pts[i].y, pts[i + 1].x, pts[i + 1].y, color, width);
}

// 波紋の図: 左の顔から声が出て、反射(粒)と残響(波)が右へ広がる。外へ行くほど遅い音
void EditorView::drawMap (const Layout& l)
{
	const D2D1_RECT_F r = l.map;
	fillRect (r, Theme::PlotBottom);
	wchar_t buf[64];
	const Params p = paramsOf (controller_);
	const RoomModel m = RoomModel::build (p);
	auto partGain = [this] (ParamID sw, ParamID gain) {
		return controller_->on (sw) ? std::pow (10.0, controller_->plain (gain) / 20.0) : 0.0;
	};
	const double dryGain = partGain (kParamDirectOn, kParamDirectGain);
	const double earlyGain = partGain (kParamEarlyOn, kParamEarlyGain);
	const double reverbGain = partGain (kParamReverbOn, kParamReverbGain);
	auto todb = [] (double a) { return 20.0 * std::log10 (std::max (1e-6, std::fabs (a))); };
	auto withAlpha = [] (D2D1_COLOR_F c, double a) {
		c.a = static_cast<float> (std::clamp (a, 0.0, 1.0));
		return c;
	};

	rt ()->PushAxisAlignedClip (r, D2D1_ANTIALIAS_MODE_ALIASED);

	// 残響: 角度 = 音の高さ(上が高い)、縁 = その高さの音が -60dB になる時刻
	float edge = 0.0f; // 中央の縁の半径
	if (reverbGain > 0.0)
	{
		double decayMs[kMapPoints + 1], cosA[kMapPoints + 1], sinA[kMapPoints + 1];
		for (int i = 0; i <= kMapPoints; ++i)
		{
			const double u = static_cast<double> (i) / kMapPoints; // 0 = 下(低い音)、1 = 上(高い音)
			decayMs[i] = decayAt (kMapLowHz * std::pow (kMapHighHz / kMapLowHz, u), p) * 1000.0;
			const double a = kMapAngle * (1.0 - 2.0 * u);
			cosA[i] = std::cos (a);
			sinA[i] = std::sin (a);
		}
		// q: 0 = 残響の始まり、1 = 消える所
		auto contour = [&] (double q) {
			std::vector<D2D1_POINT_2F> pts;
			for (int i = 0; i <= kMapPoints; ++i)
			{
				const float rad = timeToRadius (l, m.preDelayMs + decayMs[i] * q);
				pts.push_back (D2D1::Point2F (l.cx + rad * static_cast<float> (cosA[i]), l.cy + rad * static_cast<float> (sinA[i])));
			}
			return pts;
		};
		const std::vector<D2D1_POINT_2F> inner = contour (0.0);
		// 濃さは残響の量で変える。薄い面を重ねて、外へ行くほど暗くする
		const double strength = std::clamp ((m.reverbStartDb + todb (reverbGain) + 45.0) / 35.0, 0.15, 1.0);
		constexpr int kLayers = 24;
		for (int k = kLayers; k >= 1; --k)
		{
			std::vector<D2D1_POINT_2F> poly = contour (std::pow (static_cast<double> (k) / kLayers, 2.4));
			poly.insert (poly.end (), inner.rbegin (), inner.rend ());
			fillPolygon (poly, withAlpha (Theme::SpecTop, 0.075 * strength));
		}
		constexpr int kRings = 7;
		for (int k = 0; k < kRings; ++k)
		{
			const double u = (k + ripple_) / kRings;
			strokePolyline (contour (std::pow (u, 2.2)), withAlpha (kReverbColor, 0.7 * strength * (1.0 - u) * std::min (1.0, u * 8.0)), 1.5f);
		}
		strokePolyline (inner, withAlpha (kReverbColor, 0.7 * strength), 1.5f);
		strokePolyline (contour (1.0), kReverbColor, 2.0f);
		edge = timeToRadius (l, m.preDelayMs + decayMs[kMapPoints / 2]);
	}

	// 時間の目盛り(弧)
	const struct { double ms; const wchar_t* text; } marks[] = {
	    {30.0, L"30 ms"}, {100.0, L"100"}, {300.0, L"300"},
	    {1000.0, Madoi::tr (L"1 秒", L"1 s")}, {3000.0, Madoi::tr (L"3 秒", L"3 s")}, {10000.0, Madoi::tr (L"10 秒", L"10 s")}};
	for (const auto& e : marks)
	{
		const float rad = timeToRadius (l, e.ms);
		drawArc (l, rad, visibleAngle (l, rad, 20.0f), Theme::GridMajor, 1.0f, false);
		const double a = visibleAngle (l, rad, 12.0f);
		const float x = l.cx + rad * static_cast<float> (std::cos (a)), y = l.cy + rad * static_cast<float> (std::sin (a));
		drawText (e.text, x - 24.0f, y - 8.0f, x + 24.0f, y + 8.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	}

	// 部屋の壁(弧)と聴く人(点)。どちらもドラッグできる
	const float roomR = timeToRadius (l, std::cbrt (p.roomSize) / kSound * 1000.0);
	const float distR = timeToRadius (l, p.distance / kSound * 1000.0);
	const bool roomHot = drag_ == Drag::Room, distHot = drag_ == Drag::Distance;
	drawArc (l, roomR, visibleAngle (l, roomR, 4.0f), roomHot ? Theme::PointHot : kRoomColor, roomHot ? 2.5f : 1.5f, true);

	// 初期反射: 左チャンネルは上、右チャンネルは下。大きい粒ほど強い
	if (earlyGain > 0.0)
	{
		brush ()->SetColor (withAlpha (kEarlyColor, 0.9));
		for (int ch = 0; ch < 2; ++ch)
			for (int k = 0; k < RoomModel::kTaps; ++k)
			{
				const float rad = timeToRadius (l, m.tapMs[ch][k]);
				// 粒が重ならないように、黄金比で角度を散らす
				const double a = (0.12 + 0.88 * std::fmod (k * 0.6180339887, 1.0)) * visibleAngle (l, rad, 24.0f) * (ch ? 1.0 : -1.0);
				const float size = static_cast<float> (std::clamp ((todb (m.tapGain[ch][k] * earlyGain) + 36.0) * 0.26, 1.2, 7.0));
				rt ()->FillEllipse (D2D1::Ellipse (D2D1::Point2F (l.cx + rad * static_cast<float> (std::cos (a)),
				                                                  l.cy + rad * static_cast<float> (std::sin (a))), size, size), brush ());
			}
	}

	// 原音: 顔から聴く人への線。大きいほど濃い
	if (dryGain > 0.0)
		line (l.cx, l.cy, l.cx + distR, l.cy, withAlpha (kDirectColor, (todb (m.direct * dryGain) + 30.0) / 30.0), 2.5f);
	const D2D1_COLOR_F distColor = distHot ? Theme::PointHot : kDistColor;
	brush ()->SetColor (distColor);
	rt ()->FillEllipse (D2D1::Ellipse (D2D1::Point2F (l.cx + distR, l.cy), distHot ? 8.0f : 6.5f, distHot ? 8.0f : 6.5f), brush ());
	drawFace (l.cx - 14.0f, l.cy, 16.0f, dryGain > 0.0 ? Theme::CurveLine : Theme::KnobTrack);

	// 残響時間と、上下の向き
	if (edge > 0.0f)
	{
		swprintf (buf, 64, Madoi::tr (L"残響 %.2f 秒", L"Tail %.2f s"), p.decay);
		const bool outside = l.cx + edge + 100.0f < r.right; // 右に入らないときは縁の内側に
		const float x = outside ? l.cx + edge + 8.0f : l.cx + edge - 108.0f;
		drawText (buf, x, l.cy - 8.0f, x + 100.0f, l.cy + 8.0f, labelFormat (),
		          outside ? DWRITE_TEXT_ALIGNMENT_LEADING : DWRITE_TEXT_ALIGNMENT_TRAILING, outside ? kReverbColor : Theme::Label);
	}
	drawText (Madoi::tr (L"▲ 高い音", L"▲ Highs"), r.right - 90.0f, l.cy - 40.0f, r.right - 8.0f, l.cy - 24.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::LabelDim);
	drawText (Madoi::tr (L"▼ 低い音", L"▼ Lows"), r.right - 90.0f, l.cy + 24.0f, r.right - 8.0f, l.cy + 40.0f, labelFormat (),
	          DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::LabelDim);

	// 読み取り(右上)
	const float mouseR = std::hypot (mouseX_ - l.cx, mouseY_ - l.cy);
	const D2D1_RECT_F readout = D2D1::RectF (r.right - 260.0f, r.top + 4.0f, r.right - 8.0f, r.top + 22.0f);
	if (drag_ != Drag::None)
	{
		if (roomHot)
			swprintf (buf, 64, Madoi::tr (L"部屋 %.0f m³(一辺 %.1f m)", L"Room %.0f m³ (side %.1f m)"), p.roomSize, std::cbrt (p.roomSize));
		else
			swprintf (buf, 64, Madoi::tr (L"距離 %.2f m", L"Distance %.2f m"), p.distance);
		drawText (buf, readout.left, readout.top, readout.right, readout.bottom, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::PointHot);
	}
	else if (hover_ && inRect (r, mouseX_, mouseY_) && mouseX_ > l.cx && mouseR > kMapInner && mouseR < l.radius)
	{
		drawArc (l, mouseR, visibleAngle (l, mouseR, 0.0f), Theme::Cursor, 1.0f, false);
		const double t = radiusToTime (l, mouseR);
		swprintf (buf, 64, t < 1000.0 ? L"%.1f ms / %.1f m" : L"%.0f ms / %.0f m", t, t * kSound / 1000.0);
		drawText (buf, readout.left, readout.top, readout.right, readout.bottom, labelFormat (), DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::Label);
	}
	rt ()->PopAxisAlignedClip ();
	brush ()->SetColor (Theme::GridMajor);
	rt ()->DrawRectangle (r, brush (), 1.0f);

	// 凡例(プリセットの右)
	float x = l.left + 324.0f;
	const struct { const wchar_t* t; D2D1_COLOR_F c; } legend[] = {
	    {Madoi::tr (L"原音", L"Dry"), kDirectColor}, {Madoi::tr (L"初期反射", L"Early"), kEarlyColor}, {Madoi::tr (L"残響", L"Reverb"), kReverbColor}, {Madoi::tr (L"部屋の壁", L"Room wall"), kRoomColor}, {Madoi::tr (L"聴く人", L"Listener"), kDistColor}};
	for (auto& e : legend)
	{
		brush ()->SetColor (e.c);
		rt ()->FillEllipse (D2D1::Ellipse (D2D1::Point2F (x + 5.0f, 17.0f), 4.5f, 4.5f), brush ());
		drawText (e.t, x + 15.0f, 7.0f, x + 110.0f, 27.0f, labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::Label);
		x += 28.0f + (uiJapanese () ? 13.0f : 7.0f) * static_cast<float> (wcslen (e.t));
	}
	if (p.distance > std::cbrt (p.roomSize))
		drawText (Madoi::tr (L"距離が部屋より大きい(不自然になりやすい)", L"Distance exceeds the room (may sound unnatural)"), r.left + 8.0f, r.top + 4.0f, r.left + 400.0f, r.top + 22.0f,
		          labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING, Theme::ClipOn);
}

void EditorView::drawMixer (const Layout& l)
{
	fillRect (D2D1::RectF (l.mixLeft - 8.0f, 32.0f, l.panelLeft, l.height), Theme::PanelBackground);
	line (l.mixLeft - 8.0f, 32.0f, l.mixLeft - 8.0f, l.height, Theme::GridMajor);
	for (int k = 0; k < 3; ++k)
	{
		const D2D1_RECT_F b = partRect (l, k);
		drawButton (*this, b, kPartName[k], controller_->on (kPartSwitch[k]));
		knobs_[15 + k].setCenter ((b.left + b.right) * 0.5f, b.bottom + 80.0f);
		knobs_[15 + k].draw (*this, controller_, controller_->on (kPartSwitch[k]) ? Theme::Accent : Theme::KnobTrack);
	}
	// 1 行では入りきらないので 2 行に分ける
	const wchar_t* hint[2] = {Madoi::tr (L"クリックで オン/オフ", L"Click to toggle on/off."),
	                          Madoi::tr (L"Send で使うときは原音をオフ", L"Turn Dry off when used as a send.")};
	for (int k = 0; k < 2; ++k)
		drawText (hint[k], l.mixLeft + 4.0f, l.top + 170.0f + k * 18.0f, l.panelLeft - 4.0f, l.top + 188.0f + k * 18.0f, labelFormat (),
		          DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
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
		ofn.lpstrFilter = Madoi::tr (L"MadoiReverb プリセット (*.mrvb)\0*.mrvb\0", L"MadoiReverb preset (*.mrvb)\0*.mrvb\0");
		ofn.lpstrFile = file;
		ofn.nMaxFile = MAX_PATH;
		ofn.lpstrInitialDir = dir.c_str ();
		ofn.lpstrDefExt = L"mrvb";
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
					MessageBoxW (hwnd_, Madoi::tr (L"保存できませんでした。", L"Could not save the file."), L"MadoiReverb", MB_OK | MB_ICONWARNING);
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
					MessageBoxW (hwnd_, Madoi::tr (L"プリセットとして読めませんでした。", L"Could not read the file as a preset."), L"MadoiReverb", MB_OK | MB_ICONWARNING);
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
bool EditorView::knobEnabled (const ParamKnob& k)
{
	if (!controller_)
		return false;
	if (k.id () == kParamPreDelay)
		return !controller_->on (kParamLink);
	return true;
}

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

EditorView::Drag EditorView::markerAt (const Layout& l, float x, float y)
{
	if (!controller_ || !inRect (l.map, x, y))
		return Drag::None;
	const float distR = timeToRadius (l, controller_->plain (kParamDistance) / kSound * 1000.0);
	if (std::hypot (x - l.cx - distR, y - l.cy) <= 11.0f)
		return Drag::Distance;
	const float roomR = timeToRadius (l, std::cbrt (controller_->plain (kParamRoomSize)) / kSound * 1000.0);
	if (x > l.cx && std::fabs (std::hypot (x - l.cx, y - l.cy) - roomR) <= 6.0f)
		return Drag::Room;
	return Drag::None;
}

bool EditorView::onWheelNotches (float notches, bool, bool shift)
{
	computeLayout ();
	if (panel_.wheel (mouseX_, mouseY_, notches, shift, controller_))
		return true;
	if (ParamKnob* k = knobAt (mouseX_, mouseY_))
		return knobEnabled (*k) && k->wheel (mouseX_, mouseY_, notches, shift, controller_);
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
			{
				// 部屋の壁は中心からの距離、聴く人は横の位置で決める
				const float rad = drag_ == Drag::Room ? std::hypot (mouseX_ - l.cx, mouseY_ - l.cy) : mouseX_ - l.cx;
				const double meters = radiusToTime (l, rad) * kSound / 1000.0;
				const ParamID id = drag_ == Drag::Room ? kParamRoomSize : kParamDistance;
				const double v = specOf (id).clamp (drag_ == Drag::Room ? meters * meters * meters : meters);
				const double n = specOf (id).toNormalized (v);
				controller_->setParamNormalized (id, n);
				controller_->performEdit (id, n);
			}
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
			if (inRect (linkRect (), mouseX_, mouseY_))
			{
				controller_->toggle (kParamLink);
				return 0;
			}
			for (int k = 0; k < 3; ++k)
				if (inRect (partRect (l, k), mouseX_, mouseY_))
				{
					controller_->toggle (kPartSwitch[k]);
					return 0;
				}
			if (ParamKnob* k = knobAt (mouseX_, mouseY_))
			{
				if (knobEnabled (*k) && k->mouseDown (mouseX_, mouseY_, controller_))
					SetCapture (hwnd_);
				return 0;
			}
			const Drag d = markerAt (l, mouseX_, mouseY_);
			if (d != Drag::None)
			{
				drag_ = d;
				controller_->beginEdit (d == Drag::Room ? kParamRoomSize : kParamDistance);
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
				controller_->endEdit (drag_ == Drag::Room ? kParamRoomSize : kParamDistance);
				drag_ = Drag::None;
				handled = true;
			}
			if (handled && GetCapture () == hwnd_)
				ReleaseCapture ();
			return 0;
		}
		case WM_CAPTURECHANGED:
			for (auto& k : knobs_)
				k.cancelDrag (controller_);
			panel_.cancelDrag (controller_);
			if (drag_ != Drag::None && controller_)
				controller_->endEdit (drag_ == Drag::Room ? kParamRoomSize : kParamDistance);
			drag_ = Drag::None;
			return 0;
		case WM_LBUTTONDBLCLK:
			computeLayout ();
			if (!controller_)
				return 0;
			if (panel_.doubleClick (mouseX_, mouseY_, controller_))
				return 0;
			if (ParamKnob* k = knobAt (mouseX_, mouseY_))
				if (knobEnabled (*k))
					k->doubleClick (mouseX_, mouseY_, controller_);
			return 0;
		case WM_SETCURSOR:
			if (LOWORD (lp) == HTCLIENT)
			{
				const Layout l = computeLayout ();
				LPCWSTR id = IDC_ARROW;
				if (panel_.knobDragging () || panel_.hitKnob (mouseX_, mouseY_) || draggingKnob () ||
				    (knobAt (mouseX_, mouseY_) && knobEnabled (*knobAt (mouseX_, mouseY_))))
					id = IDC_SIZENS;
				else if (drag_ != Drag::None || markerAt (l, mouseX_, mouseY_) != Drag::None)
					id = IDC_SIZEWE;
				else if (inRect (presetRect (), mouseX_, mouseY_) || inRect (linkRect (), mouseX_, mouseY_))
					id = IDC_HAND;
				SetCursor (LoadCursorW (nullptr, id));
				return TRUE;
			}
			break;
		default: break;
	}
	return D2DView::handleMessage (msg, wp, lp);
}

} // namespace Reverb
