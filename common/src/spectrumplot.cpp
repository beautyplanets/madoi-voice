// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "spectrumplot.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace Madoi {

void SpectrumPlot::setRect (float left, float top, float right, float bottom)
{
	left_ = left;
	top_ = top;
	right_ = std::max (left + 10.0f, right);
	bottom_ = std::max (top + 10.0f, bottom);
}

float SpectrumPlot::freqToX (double hz) const
{
	const double t = std::log (hz / SpectrumAnalyzer::kMinHz) /
	                 std::log (SpectrumAnalyzer::kMaxHz / SpectrumAnalyzer::kMinHz);
	return left_ + static_cast<float> (t) * width ();
}

double SpectrumPlot::xToFreq (float x) const
{
	const double t = (x - left_) / width ();
	return SpectrumAnalyzer::kMinHz * std::pow (SpectrumAnalyzer::kMaxHz / SpectrumAnalyzer::kMinHz, t);
}

float SpectrumPlot::specDbToY (float db) const
{
	return top_ + (specTop_ - db) / (specTop_ - specBottom_) * height ();
}

float SpectrumPlot::yToSpecDb (float y) const
{
	return specTop_ - (y - top_) / height () * (specTop_ - specBottom_);
}

void SpectrumPlot::update (double dt, SharedState* s)
{
	const double sr = s ? s->sampleRate.load () : 48000.0;
	in_.update (s ? &s->input : nullptr, sr, dt);
	out_.update (s ? &s->output : nullptr, sr, dt);
}

void SpectrumPlot::createResources (D2DView& v)
{
	plotBg_ = v.makeVerticalGradient (Theme::PlotTop, Theme::PlotBottom);
	specFill_ = v.makeVerticalGradient (Theme::SpecTop, Theme::SpecBottom);
}

void SpectrumPlot::discardResources ()
{
	plotBg_.Reset ();
	specFill_.Reset ();
}

void SpectrumPlot::drawBackground (D2DView& v)
{
	if (!plotBg_)
		return;
	plotBg_->SetStartPoint (D2D1::Point2F (0, top_));
	plotBg_->SetEndPoint (D2D1::Point2F (0, bottom_));
	v.rt ()->FillRectangle (D2D1::RectF (left_, top_, right_, bottom_), plotBg_.Get ());
}

void SpectrumPlot::drawFreqGrid (D2DView& v)
{
	static const double kLines[] = {20,   30,   40,   50,   60,   70,   80,   90,    100,  200,
	                                300,  400,  500,  600,  700,  800,  900,  1000,  2000, 3000,
	                                4000, 5000, 6000, 7000, 8000, 9000, 10000, 20000};
	struct Label
	{
		double hz;
		const wchar_t* text;
	};
	static const Label kLabels[] = {{20, L"20"},    {30, L"30"},   {50, L"50"},   {70, L"70"},
	                                {100, L"100"},  {200, L"200"}, {300, L"300"}, {500, L"500"},
	                                {700, L"700"},  {1000, L"1K"}, {2000, L"2K"}, {3000, L"3K"},
	                                {5000, L"5K"},  {7000, L"7K"}, {10000, L"10K"}, {20000, L"20K"}};
	for (double hz : kLines)
	{
		const bool major = (hz == 100 || hz == 1000 || hz == 10000);
		const float x = freqToX (hz);
		v.line (x, top_, x, bottom_, major ? Theme::GridMajor : Theme::GridMinor);
	}
	for (const Label& lb : kLabels)
	{
		const float x = freqToX (lb.hz);
		v.drawText (lb.text, x - 30.0f, bottom_ + 4.0f, x + 30.0f, bottom_ + 24.0f, v.labelFormat (),
		            DWRITE_TEXT_ALIGNMENT_CENTER, Theme::Label);
	}
}

void SpectrumPlot::drawSpecAxis (D2DView& v, float rightLimit)
{
	wchar_t buf[32];
	const float span = specTop_ - specBottom_;
	const int step = span >= 48.0f ? 6 : 3;
	int db = static_cast<int> (std::floor (specTop_ / step)) * step;
	for (; db >= specBottom_ - 0.01f; db -= step)
	{
		const float y = specDbToY (static_cast<float> (db));
		if (y < top_ - 0.5f)
			continue;
		v.line (right_, y, right_ + 5.0f, y, Theme::LabelDim);
		swprintf (buf, 32, L"%d", db);
		v.drawText (buf, right_ + 8.0f, y - 10.0f, rightLimit, y + 10.0f, v.labelFormat (),
		            DWRITE_TEXT_ALIGNMENT_LEADING, Theme::LabelDim);
	}
}

void SpectrumPlot::buildPoints (const SpectrumAnalyzer& a, std::vector<D2D1_POINT_2F>& pts) const
{
	const int n = a.pointCount ();
	pts.resize (n);
	const float minY = top_ - 2.0f;
	const float maxY = bottom_ + 1.0f;
	for (int i = 0; i < n; ++i)
	{
		const float x = left_ + width () * static_cast<float> (i) / (n - 1);
		const float y = std::max (minY, std::min (maxY, specDbToY (a.levelDb (i))));
		pts[i] = D2D1::Point2F (x, y);
	}
}

// 処理後を主役(青緑)に、処理前を半透明の紫で重ねる。
// 削った帯域は処理前がはみ出して見え、持ち上げた帯域は処理後が上に出る。
void SpectrumPlot::drawSpectra (D2DView& v)
{
	std::vector<D2D1_POINT_2F> in, out;
	buildPoints (out_, out);
	const float base = bottom_ + 1.0f;
	if (showInput)
	{
		buildPoints (in_, in);
		v.brush ()->SetColor (Theme::InFill);
		v.fillUnder (in, base, v.brush ());
	}
	if (specFill_)
	{
		specFill_->SetStartPoint (D2D1::Point2F (0, top_));
		specFill_->SetEndPoint (D2D1::Point2F (0, bottom_));
		v.fillUnder (out, base, specFill_.Get ());
	}
	if (showInput)
		v.strokePolyline (in, Theme::InLine);
	v.strokePolyline (out, Theme::SpecLine);
}

void SpectrumPlot::drawFrame (D2DView& v)
{
	v.brush ()->SetColor (Theme::GridMajor);
	v.rt ()->DrawRectangle (D2D1::RectF (left_, top_, right_, bottom_), v.brush (), 1.0f);
}

D2D1_RECT_F SpectrumPlot::legendInputRect () const
{
	return D2D1::RectF (left_ + 70.0f, top_ + 6.0f, left_ + 150.0f, top_ + 22.0f);
}

void SpectrumPlot::drawLegend (D2DView& v, const wchar_t* outName, const wchar_t* inName)
{
	const float y0 = top_ + 6.0f, y1 = top_ + 22.0f;
	const float sq = 9.0f, cy = (y0 + y1) * 0.5f;

	float x = left_ + 8.0f;
	v.fillRect (D2D1::RectF (x, cy - sq * 0.5f, x + sq, cy + sq * 0.5f), Theme::SpecLine);
	v.drawText (outName, x + sq + 4.0f, y0, x + 60.0f, y1, v.labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	            Theme::Label);

	// 処理前(表示中は塗り、非表示は枠だけ)
	const D2D1_RECT_F r = legendInputRect ();
	x = r.left;
	const D2D1_RECT_F box = D2D1::RectF (x, cy - sq * 0.5f, x + sq, cy + sq * 0.5f);
	if (showInput)
	{
		v.fillRect (box, Theme::InLine);
	}
	else
	{
		v.brush ()->SetColor (Theme::LabelDim);
		v.rt ()->DrawRectangle (box, v.brush (), 1.0f);
	}
	v.drawText (inName, x + sq + 4.0f, y0, r.right, y1, v.labelFormat (), DWRITE_TEXT_ALIGNMENT_LEADING,
	            showInput ? Theme::Label : Theme::LabelDim);
}

bool SpectrumPlot::legendClick (float x, float y)
{
	const D2D1_RECT_F r = legendInputRect ();
	if (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom)
	{
		showInput = !showInput;
		return true;
	}
	return false;
}

void SpectrumPlot::shiftRange (float notches, bool zoom)
{
	if (zoom)
	{
		const float center = (specTop_ + specBottom_) * 0.5f;
		float span = (specTop_ - specBottom_) - notches * 6.0f;
		span = std::max (24.0f, std::min (120.0f, span));
		specTop_ = center + span * 0.5f;
		specBottom_ = center - span * 0.5f;
	}
	else
	{
		specTop_ += notches * 3.0f;
		specBottom_ += notches * 3.0f;
	}
	// 上端は -60〜+12dB の範囲に収める
	float shift = 0.0f;
	if (specTop_ > 12.0f)
		shift = 12.0f - specTop_;
	if (specTop_ < -60.0f)
		shift = -60.0f - specTop_;
	specTop_ += shift;
	specBottom_ += shift;
}

void SpectrumPlot::resetRange ()
{
	specTop_ = -18.0f;
	specBottom_ = -72.0f;
}

} // namespace Madoi
