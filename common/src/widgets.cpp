// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "widgets.h"

#include "mappedparam.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace Madoi {

namespace {
constexpr double kPi = 3.14159265358979323846;
}

void drawKnob (D2DView& v, D2D1_POINT_2F c, float r, double t, double t0, const D2D1_COLOR_F& accent)
{
	auto angleOf = [] (double x) { return (-135.0 + 270.0 * x) * kPi / 180.0; }; // 0 = 真上、時計回りが正
	auto pointAt = [&] (double ang, float rad) {
		return D2D1::Point2F (c.x + static_cast<float> (std::sin (ang)) * rad,
		                      c.y - static_cast<float> (std::cos (ang)) * rad);
	};
	auto arc = [&] (double a0, double a1, float rad, const D2D1_COLOR_F& col, float width) {
		if (std::fabs (a1 - a0) < 1e-4)
			return;
		const int n = std::max (2, static_cast<int> (std::fabs (a1 - a0) / (kPi / 90.0)) + 1);
		std::vector<D2D1_POINT_2F> pts (n);
		for (int i = 0; i < n; ++i)
			pts[i] = pointAt (a0 + (a1 - a0) * i / (n - 1), rad);
		v.strokePolyline (pts, col, width);
	};
	t = std::max (0.0, std::min (1.0, t));
	arc (angleOf (0.0), angleOf (1.0), r + 5.0f, Theme::KnobTrack, 4.0f);
	arc (angleOf (t0), angleOf (t), r + 5.0f, accent, 4.0f);

	const D2D1_ELLIPSE body = D2D1::Ellipse (c, r - 2.0f, r - 2.0f);
	v.brush ()->SetColor (Theme::KnobBody);
	v.rt ()->FillEllipse (body, v.brush ());
	v.brush ()->SetColor (Theme::KnobEdge);
	v.rt ()->DrawEllipse (body, v.brush (), 1.0f);
	const D2D1_POINT_2F p0 = pointAt (angleOf (t), 6.0f);
	const D2D1_POINT_2F p1 = pointAt (angleOf (t), r - 4.0f);
	v.line (p0.x, p0.y, p1.x, p1.y, Theme::PointHot, 2.5f);
}

void drawButton (D2DView& v, const D2D1_RECT_F& r, const wchar_t* label, bool on)
{
	const D2D1_ROUNDED_RECT rr = {r, 3.0f, 3.0f};
	v.brush ()->SetColor (on ? Theme::Accent : Theme::ButtonFace);
	v.rt ()->FillRoundedRectangle (rr, v.brush ());
	v.brush ()->SetColor (Theme::ButtonEdge);
	v.rt ()->DrawRoundedRectangle (rr, v.brush (), 1.0f);
	v.drawText (label, r.left, r.top, r.right, r.bottom, v.labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
	            on ? Theme::AccentText : Theme::Label);
}

//------------------------------------------------------------------------------
// OutputPanel
//------------------------------------------------------------------------------
void OutputPanel::setBounds (float left, float right, float top, float bottom, float height)
{
	left_ = left;
	right_ = right;
	top_ = top;
	bottom_ = bottom;
	height_ = height;
}

D2D1_POINT_2F OutputPanel::knobCenter () const
{
	return D2D1::Point2F ((left_ + right_) * 0.5f, top_ + 42.0f);
}

bool OutputPanel::hitKnob (float x, float y) const
{
	const D2D1_POINT_2F c = knobCenter ();
	const float dx = x - c.x, dy = y - c.y;
	return dx * dx + dy * dy <= 32.0f * 32.0f;
}

D2D1_RECT_F OutputPanel::meterRect (int ch) const
{
	const float w = 14.0f, gap = 4.0f;
	const float x0 = left_ + 52.0f + ch * (w + gap);
	return D2D1::RectF (x0, top_ + 140.0f, x0 + w, bottom_);
}

D2D1_RECT_F OutputPanel::clipRect (int ch) const
{
	const D2D1_RECT_F m = meterRect (ch);
	return D2D1::RectF (m.left, m.top - 10.0f, m.right, m.top - 3.0f);
}

float OutputPanel::meterDbToY (const D2D1_RECT_F& r, float db) const
{
	const float t = (kMeterTopDb - db) / (kMeterTopDb - kMeterBottomDb);
	return r.top + std::max (0.0f, std::min (1.0f, t)) * (r.bottom - r.top);
}

void OutputPanel::update (double dt, SharedState* s, bool autoClear)
{
	for (int ch = 0; ch < 2; ++ch)
	{
		const float peak = s ? s->peak[ch].take () : 0.0f;
		const float db = peak > 1e-6f ? 20.0f * std::log10 (peak) : -120.0f;
		clipAge_[ch] += dt;
		if (peak >= 1.0f)
		{
			clip_[ch] = true;
			clipAge_[ch] = 0.0;
		}
		else if (clip_[ch] && autoClear && clipAge_[ch] > kClipHoldSec)
		{
			clip_[ch] = false; // 最後に超えてから 5 秒たったら消す
		}

		const float fall = static_cast<float> (24.0 * dt);
		meterDb_[ch] = std::max (db, meterDb_[ch] - fall);

		holdAge_[ch] += dt;
		if (db >= holdDb_[ch])
		{
			holdDb_[ch] = db;
			holdAge_[ch] = 0.0;
		}
		else if (holdAge_[ch] > 1.5)
		{
			holdDb_[ch] = std::max (meterDb_[ch], holdDb_[ch] - fall);
		}
	}
}

void OutputPanel::draw (D2DView& v, double gainDb)
{
	// 背景と区切り
	v.fillRect (D2D1::RectF (left_, 0.0f, right_, height_), Theme::PanelBackground);
	v.line (left_, 0.0f, left_, height_, Theme::GridMajor);

	// ノブ
	const D2D1_POINT_2F c = knobCenter ();
	const float r = 24.0f;
	drawKnob (v, c, r, gainDbToNormalized (gainDb), gainDbToNormalized (0.0), Theme::Accent);
	wchar_t buf[32];
	swprintf (buf, 32, L"%+.1f dB", gainDb);
	v.drawText (buf, left_, c.y + r + 6.0f, right_, c.y + r + 24.0f, v.labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
	            Theme::Label);

	// メーター
	const D2D1_RECT_F m0 = meterRect (0);
	const D2D1_RECT_F m1 = meterRect (1);
	for (int db = static_cast<int> (kMeterTopDb); db >= static_cast<int> (kMeterBottomDb); db -= 6)
	{
		const float y = meterDbToY (m0, static_cast<float> (db));
		v.line (m0.left - 5.0f, y, m0.left - 1.0f, y, Theme::LabelDim);
		swprintf (buf, 32, L"%d", db);
		v.drawText (buf, left_ + 2.0f, y - 9.0f, m0.left - 7.0f, y + 9.0f, v.labelFormat (),
		            DWRITE_TEXT_ALIGNMENT_TRAILING, Theme::LabelDim);
	}

	for (int ch = 0; ch < 2; ++ch)
	{
		const D2D1_RECT_F m = ch == 0 ? m0 : m1;
		v.fillRect (m, Theme::MeterBack);

		const float yLevel = meterDbToY (m, meterDb_[ch]);
		struct Zone
		{
			float lo, hi;
			D2D1_COLOR_F col;
		};
		const Zone zones[] = {{kMeterBottomDb, -6.0f, Theme::MeterLow},
		                      {-6.0f, 0.0f, Theme::MeterMid},
		                      {0.0f, kMeterTopDb, Theme::MeterHigh}};
		for (const Zone& z : zones)
		{
			const float yTop = std::max (yLevel, meterDbToY (m, z.hi));
			const float yBot = meterDbToY (m, z.lo);
			if (yTop < yBot)
				v.fillRect (D2D1::RectF (m.left + 1.0f, yTop, m.right - 1.0f, yBot), z.col);
		}
		if (holdDb_[ch] > kMeterBottomDb)
		{
			const float yh = meterDbToY (m, holdDb_[ch]);
			v.line (m.left + 1.0f, yh, m.right - 1.0f, yh, Theme::MeterHold, 2.0f);
		}
		const float y0 = meterDbToY (m, 0.0f);
		v.line (m.left, y0, m.right, y0, Theme::ZeroLine);
		v.fillRect (clipRect (ch), clip_[ch] ? Theme::ClipOn : Theme::ClipOff);
	}

	v.drawText (L"L", m0.left - 4.0f, bottom_ + 2.0f, m0.right + 4.0f, bottom_ + 20.0f, v.labelFormat (),
	            DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	v.drawText (L"R", m1.left - 4.0f, bottom_ + 2.0f, m1.right + 4.0f, bottom_ + 20.0f, v.labelFormat (),
	            DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	const float hold = std::max (holdDb_[0], holdDb_[1]);
	if (hold > -100.0f)
		swprintf (buf, 32, L"%.1f", hold);
	else
		swprintf (buf, 32, L"-inf");
	v.drawText (buf, left_, m0.top - 30.0f, right_, m0.top - 12.0f, v.labelFormat (), DWRITE_TEXT_ALIGNMENT_CENTER,
	            clip_[0] || clip_[1] ? Theme::MeterHigh : Theme::Label);
}

bool OutputPanel::mouseDown (float x, float y, ControllerBase* c)
{
	if (c && hitKnob (x, y))
	{
		dragging_ = true;
		lastY_ = y;
		dragDb_ = c->outputGainDb ();
		c->beginGainEdit ();
		return true;
	}
	for (int ch = 0; ch < 2; ++ch)
	{
		const D2D1_RECT_F cr = clipRect (ch);
		if (x >= cr.left - 2 && x <= cr.right + 2 && y >= cr.top - 2 && y <= cr.bottom + 2)
		{
			clip_[0] = clip_[1] = false;
			return true;
		}
	}
	return false;
}

// 上へ 1DIP で 0.1dB(Shift で 0.01dB)
bool OutputPanel::mouseMove (float y, bool shift, ControllerBase* c)
{
	if (!dragging_ || !c)
		return false;
	dragDb_ += (lastY_ - y) * (shift ? 0.01 : 0.1);
	lastY_ = y;
	dragDb_ = std::max (kGainMinDb, std::min (kGainMaxDb, dragDb_));
	c->setGainDb (std::round (dragDb_ * 100.0) / 100.0);
	return true;
}

bool OutputPanel::mouseUp (ControllerBase* c)
{
	if (!dragging_)
		return false;
	dragging_ = false;
	if (c)
		c->endGainEdit ();
	return true;
}

void OutputPanel::cancelDrag (ControllerBase* c)
{
	mouseUp (c);
}

bool OutputPanel::doubleClick (float x, float y, ControllerBase* c)
{
	if (!c || !hitKnob (x, y))
		return false;
	c->beginGainEdit ();
	c->setGainDb (0.0);
	c->endGainEdit ();
	return true;
}

bool OutputPanel::wheel (float x, float y, float notches, bool shift, ControllerBase* c)
{
	if (!c || !hitKnob (x, y))
		return false;
	const double stepDb = shift ? 0.1 : 0.5;
	double db = c->outputGainDb () + notches * stepDb;
	db = std::max (kGainMinDb, std::min (kGainMaxDb, std::round (db * 10.0) / 10.0));
	c->beginGainEdit ();
	c->setGainDb (db);
	c->endGainEdit ();
	return true;
}

} // namespace Madoi

namespace Madoi {

using Steinberg::Vst::EditController;
using Steinberg::Vst::ParamID;

void paramText (EditController* c, ParamID id, wchar_t* buf, size_t size)
{
	if (size == 0)
		return;
	buf[0] = 0;
	if (!c)
		return;
	const double n = c->getParamNormalized (id);
	Steinberg::Vst::Parameter* p = c->getParameterObject (id);
	if (auto* mp = dynamic_cast<MappedParameter*> (p))
	{
		mp->format (mp->toPlain (n), buf, size);
		return;
	}
	Steinberg::Vst::String128 s;
	if (c->getParamStringByValue (id, n, s) == Steinberg::kResultOk)
	{
		size_t i = 0;
		for (; s[i] && i + 1 < size && i < 127; ++i)
			buf[i] = static_cast<wchar_t> (s[i]);
		buf[i] = 0;
	}
}

void editParam (EditController* c, ParamID id, double n)
{
	if (!c)
		return;
	n = std::max (0.0, std::min (1.0, n));
	c->beginEdit (id);
	c->setParamNormalized (id, n);
	c->performEdit (id, n);
	c->endEdit (id);
}

//------------------------------------------------------------------------------
// ParamKnob
//------------------------------------------------------------------------------
void ParamKnob::setup (ParamID id, const wchar_t* label, double arcOrigin)
{
	id_ = id;
	label_ = label;
	arcOrigin_ = arcOrigin;
}

void ParamKnob::setCenter (float x, float y)
{
	x_ = x;
	y_ = y;
}

void ParamKnob::draw (D2DView& v, EditController* c, const D2D1_COLOR_F& accent) const
{
	const double n = c ? c->getParamNormalized (id_) : 0.0;
	v.drawText (label_, x_ - 45.0f, y_ - kRadius - 26.0f, x_ + 45.0f, y_ - kRadius - 8.0f, v.labelFormat (),
	            DWRITE_TEXT_ALIGNMENT_CENTER, Theme::LabelDim);
	drawKnob (v, D2D1::Point2F (x_, y_), kRadius, n, arcOrigin_, accent);
	wchar_t buf[64];
	paramText (c, id_, buf, 64);
	v.drawText (buf, x_ - 45.0f, y_ + kRadius + 7.0f, x_ + 45.0f, y_ + kRadius + 25.0f, v.labelFormat (),
	            DWRITE_TEXT_ALIGNMENT_CENTER, dragging_ ? Theme::PointHot : Theme::Label);
}

bool ParamKnob::hit (float x, float y) const
{
	const float dx = x - x_, dy = y - y_;
	return dx * dx + dy * dy <= (kRadius + 8.0f) * (kRadius + 8.0f);
}

void ParamKnob::set (EditController* c, double n)
{
	n = std::max (0.0, std::min (1.0, n));
	c->setParamNormalized (id_, n);
	c->performEdit (id_, n);
}

bool ParamKnob::mouseDown (float x, float y, EditController* c)
{
	if (!c || !hit (x, y))
		return false;
	dragging_ = true;
	lastY_ = y;
	dragValue_ = c->getParamNormalized (id_);
	c->beginEdit (id_);
	return true;
}

bool ParamKnob::mouseMove (float y, bool shift, EditController* c)
{
	if (!dragging_ || !c)
		return false;
	const double per = (shift ? 0.1 : 1.0) / 200.0;
	dragValue_ = std::max (0.0, std::min (1.0, dragValue_ + (lastY_ - y) * per));
	lastY_ = y;
	set (c, dragValue_);
	return true;
}

bool ParamKnob::mouseUp (EditController* c)
{
	if (!dragging_)
		return false;
	dragging_ = false;
	if (c)
		c->endEdit (id_);
	return true;
}

void ParamKnob::cancelDrag (EditController* c)
{
	mouseUp (c);
}

bool ParamKnob::doubleClick (float x, float y, EditController* c)
{
	if (!c || !hit (x, y))
		return false;
	Steinberg::Vst::Parameter* p = c->getParameterObject (id_);
	if (p)
		editParam (c, id_, p->getInfo ().defaultNormalizedValue);
	return true;
}

bool ParamKnob::wheel (float x, float y, float notches, bool shift, EditController* c)
{
	if (!c || !hit (x, y))
		return false;
	const double step = shift ? 0.001 : 0.01;
	editParam (c, id_, c->getParamNormalized (id_) + notches * step);
	return true;
}

} // namespace Madoi
