// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "curve.h"

#include "base/source/fstreamer.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace BendEQ {

Curve::Curve ()
{
	reset ();
}

void Curve::reset ()
{
	pts_.clear ();
	pts_.push_back ({kMinHz, 0.0});
	pts_.push_back ({kMaxHz, 0.0});
	bands_.clear ();
	rebuild ();
}

double Curve::hzToT (double hz)
{
	return std::log (hz / kMinHz) / std::log (kMaxHz / kMinHz);
}

double Curve::tToHz (double t)
{
	return kMinHz * std::pow (kMaxHz / kMinHz, t);
}

// 行き過ぎない 3 次補間(単調 3 次エルミート / PCHIP)の各点の傾きを求める。
// 点と点の間の値は、必ずその 2 点の値の間に収まる(山・谷は点の位置にしかできない)。
void Curve::rebuild ()
{
	const int n = size ();
	t_.resize (n);
	for (int i = 0; i < n; ++i)
		t_[i] = hzToT (pts_[i].hz);
	t_.front () = 0.0;
	t_.back () = 1.0;

	m_.assign (n, 0.0);
	if (n < 2)
		return;

	std::vector<double> h (n - 1), d (n - 1);
	for (int i = 0; i < n - 1; ++i)
	{
		h[i] = std::max (1e-9, t_[i + 1] - t_[i]);
		d[i] = (pts_[i + 1].db - pts_[i].db) / h[i];
	}
	if (n == 2)
	{
		m_[0] = m_[1] = d[0];
		return;
	}

	auto sign = [] (double v) { return (v > 0.0) - (v < 0.0); };

	// 内側の点: 両側の傾きの符号が違えば 0(そこが山か谷)、同じなら重み付き調和平均
	for (int i = 1; i < n - 1; ++i)
	{
		if (sign (d[i - 1]) * sign (d[i]) <= 0)
		{
			m_[i] = 0.0;
		}
		else
		{
			const double w1 = 2.0 * h[i] + h[i - 1];
			const double w2 = h[i] + 2.0 * h[i - 1];
			m_[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i]);
		}
	}

	// 端点: 3 点の式で求め、行き過ぎないように制限する
	auto endSlope = [&] (double h0, double h1, double d0, double d1) {
		double m = ((2.0 * h0 + h1) * d0 - h0 * d1) / (h0 + h1);
		if (sign (m) != sign (d0))
			m = 0.0;
		else if (sign (d0) != sign (d1) && std::fabs (m) > 3.0 * std::fabs (d0))
			m = 3.0 * d0;
		return m;
	};
	m_[0] = endSlope (h[0], h[1], d[0], d[1]);
	m_[n - 1] = endSlope (h[n - 2], h[n - 3], d[n - 2], d[n - 3]);
}

double Curve::splineT (double t) const
{
	const int n = size ();
	if (t <= 0.0)
		return pts_.front ().db;
	if (t >= 1.0)
		return pts_.back ().db;

	// 区間を探す(点は高々 64 個なので二分探索で十分)
	int i = static_cast<int> (std::upper_bound (t_.begin (), t_.end (), t) - t_.begin ()) - 1;
	i = std::max (0, std::min (n - 2, i));
	const double h = t_[i + 1] - t_[i];
	if (h <= 0.0)
		return pts_[i].db;
	const double s = (t - t_[i]) / h;
	const double s2 = s * s, s3 = s2 * s;
	const double y = (2.0 * s3 - 3.0 * s2 + 1.0) * pts_[i].db + (s3 - 2.0 * s2 + s) * h * m_[i] +
	                 (-2.0 * s3 + 3.0 * s2) * pts_[i + 1].db + (s3 - s2) * h * m_[i + 1];
	return std::max (-kMaxDb, std::min (kMaxDb, y));
}

double Curve::splineAt (double hz) const
{
	if (hz <= kMinHz)
		return pts_.front ().db;
	if (hz >= kMaxHz)
		return pts_.back ().db;
	return splineT (hzToT (hz));
}

double Curve::bandSum (double hz) const
{
	double sum = 0.0;
	for (const Band& b : bands_)
		sum += bandDb (b, hz);
	return sum;
}

double Curve::evaluateExtended (double hz) const
{
	double v = splineAt (hz);
	if (!bands_.empty ())
		v += bandSum (hz);
	return std::max (kMinTotalDb, std::min (kMaxDb, v));
}

double Curve::evaluate (double hz) const
{
	return evaluateExtended (std::max (kMinHz, std::min (kMaxHz, hz)));
}

double Curve::evaluateT (double t) const
{
	t = std::max (0.0, std::min (1.0, t));
	double v = splineT (t);
	if (!bands_.empty ())
		v += bandSum (tToHz (t));
	return std::max (kMinTotalDb, std::min (kMaxDb, v));
}

// 1 バンドの振幅特性(dB)。アナログのプロトタイプ(RBJ の式)を周波数 hz で評価する。
// デジタル化による高域の歪み(双一次変換のワープ)が無いので、20kHz 付近まで設計どおりの形になる。
double Curve::bandDb (const Band& b, double hz)
{
	if (hz <= 0.0)
	{
		if (b.type == BandType::HighPass)
			return -300.0;
		hz = 1e-6;
	}
	const double x = hz / b.hz;
	using cd = std::complex<double>;
	const cd s (0.0, x);
	const double q = std::max (kMinQ, b.q);
	switch (b.type)
	{
		case BandType::Peak:
		{
			const double A = std::pow (10.0, b.db / 40.0);
			const cd h = (s * s + s * (A / q) + 1.0) / (s * s + s / (A * q) + 1.0);
			return 20.0 * std::log10 (std::abs (h));
		}
		case BandType::LowShelf:
		{
			const double A = std::pow (10.0, b.db / 40.0);
			const double sa = std::sqrt (A);
			const cd h = A * (s * s + (sa / q) * s + A) / (A * s * s + (sa / q) * s + 1.0);
			return 20.0 * std::log10 (std::abs (h));
		}
		case BandType::HighShelf:
		{
			const double A = std::pow (10.0, b.db / 40.0);
			const double sa = std::sqrt (A);
			const cd h = A * (A * s * s + (sa / q) * s + 1.0) / (s * s + (sa / q) * s + A);
			return 20.0 * std::log10 (std::abs (h));
		}
		case BandType::HighPass:
		case BandType::LowPass:
		{
			// Butterworth: |H|^2 = 1 / (1 + (f0/f)^(2n))(ハイパス)、1 / (1 + (f/f0)^(2n))(ローパス)
			const double n = std::max (1, b.slope / 6);
			const double r = (b.type == BandType::HighPass) ? 1.0 / x : x;
			const double lr = 2.0 * n * std::log10 (r); // log10(r^(2n))
			if (lr > 30.0)
				return -10.0 * lr; // 十分減衰している所(桁あふれを避ける)
			return -10.0 * std::log10 (1.0 + std::pow (10.0, lr));
		}
	}
	return 0.0;
}

Band Curve::clampBand (const Band& b)
{
	Band r = b;
	if (static_cast<int> (r.type) < 0 || static_cast<int> (r.type) > 4)
		r.type = BandType::Peak;
	if (!std::isfinite (r.hz))
		r.hz = 1000.0;
	if (!std::isfinite (r.db))
		r.db = 0.0;
	if (!std::isfinite (r.q))
		r.q = 1.0;
	r.hz = std::max (kMinHz, std::min (kMaxHz, r.hz));
	r.db = std::max (-kMaxDb, std::min (kMaxDb, r.db));
	r.q = std::max (kMinQ, std::min (kMaxQ, r.q));
	r.slope = std::max (6, std::min (48, (r.slope + 3) / 6 * 6));
	if (r.isFilter ())
		r.db = 0.0;
	return r;
}

int Curve::addBand (const Band& b)
{
	if (bandCount () >= kMaxBands)
		return -1;
	bands_.push_back (clampBand (b));
	return bandCount () - 1;
}

bool Curve::removeBand (int i)
{
	if (i < 0 || i >= bandCount ())
		return false;
	bands_.erase (bands_.begin () + i);
	return true;
}

void Curve::setBand (int i, const Band& b)
{
	if (i < 0 || i >= bandCount ())
		return;
	bands_[i] = clampBand (b);
}

int Curve::insert (double hz, double db)
{
	if (size () >= kMaxPoints)
		return -1;
	const double t = hzToT (hz);
	if (t <= kMinGapT || t >= 1.0 - kMinGapT)
		return -1;

	int i = 1;
	while (i < size () && t_[i] < t)
		++i;
	// 前後の点に近すぎる場所には置かない
	if (t - t_[i - 1] < kMinGapT || t_[i] - t < kMinGapT)
		return -1;

	pts_.insert (pts_.begin () + i, CurvePoint {hz, std::max (-kMaxDb, std::min (kMaxDb, db))});
	rebuild ();
	return i;
}

bool Curve::remove (int index)
{
	if (index <= 0 || index >= size () - 1)
		return false;
	pts_.erase (pts_.begin () + index);
	rebuild ();
	return true;
}

void Curve::move (int index, double hz, double db)
{
	if (index < 0 || index >= size ())
		return;
	CurvePoint& p = pts_[index];
	p.db = std::max (-kMaxDb, std::min (kMaxDb, db));
	if (!isEndpoint (index))
	{
		const double lo = t_[index - 1] + kMinGapT;
		const double hi = t_[index + 1] - kMinGapT;
		double t = hzToT (hz);
		if (lo <= hi)
			t = std::max (lo, std::min (hi, t));
		else
			t = (t_[index - 1] + t_[index + 1]) * 0.5;
		p.hz = tToHz (t);
	}
	rebuild ();
}

std::vector<double> Curve::serialize () const
{
	std::vector<double> v;
	v.reserve (3 + pts_.size () * 2 + bands_.size () * 5);
	v.push_back (-1.0);
	v.push_back (static_cast<double> (pts_.size ()));
	for (const auto& p : pts_)
	{
		v.push_back (p.hz);
		v.push_back (p.db);
	}
	v.push_back (static_cast<double> (bands_.size ()));
	for (const auto& b : bands_)
	{
		v.push_back (static_cast<double> (static_cast<int> (b.type)));
		v.push_back (b.hz);
		v.push_back (b.db);
		v.push_back (b.q);
		v.push_back (static_cast<double> (b.slope));
	}
	return v;
}

// 壊れたデータは受け付けない(false を返し、内容は変えない)
bool Curve::deserialize (const double* data, size_t count)
{
	if (!data || count < 1)
		return false;

	const double* pd = data;
	size_t np = 0;
	const double* bd = nullptr;
	size_t nb = 0;
	if (data[0] == -1.0)
	{
		if (count < 2 || !std::isfinite (data[1]))
			return false;
		np = static_cast<size_t> (data[1]);
		pd = data + 2;
		if (count < 2 + np * 2 + 1)
			return false;
		nb = static_cast<size_t> (data[2 + np * 2]);
		bd = data + 3 + np * 2;
		if (nb > static_cast<size_t> (kMaxBands) || count < 3 + np * 2 + nb * 5)
			return false;
	}
	else
	{
		if ((count % 2) != 0)
			return false;
		np = count / 2;
	}
	if (np < 2 || np > static_cast<size_t> (kMaxPoints))
		return false;

	std::vector<CurvePoint> pts;
	for (size_t i = 0; i < np; ++i)
	{
		const double hz = pd[i * 2];
		const double db = pd[i * 2 + 1];
		if (!std::isfinite (hz) || !std::isfinite (db))
			return false;
		pts.push_back ({hz, std::max (-kMaxDb, std::min (kMaxDb, db))});
	}
	pts.front ().hz = kMinHz;
	pts.back ().hz = kMaxHz;
	for (size_t i = 1; i < pts.size (); ++i)
	{
		if (hzToT (pts[i].hz) - hzToT (pts[i - 1].hz) < kMinGapT * 0.5)
			return false;
	}

	std::vector<Band> bands;
	for (size_t i = 0; i < nb; ++i)
	{
		const double* q = bd + i * 5;
		for (int k = 0; k < 5; ++k)
			if (!std::isfinite (q[k]))
				return false;
		Band b;
		b.type = static_cast<BandType> (static_cast<int> (q[0]));
		b.hz = q[1];
		b.db = q[2];
		b.q = q[3];
		b.slope = static_cast<int> (q[4]);
		bands.push_back (clampBand (b));
	}

	pts_ = std::move (pts);
	bands_ = std::move (bands);
	rebuild ();
	return true;
}

bool Curve::operator== (const Curve& other) const
{
	if (pts_.size () != other.pts_.size ())
		return false;
	for (size_t i = 0; i < pts_.size (); ++i)
		if (pts_[i].hz != other.pts_[i].hz || pts_[i].db != other.pts_[i].db)
			return false;
	return bands_ == other.bands_;
}

void writeCurve (Steinberg::IBStreamer& stream, const Curve& curve)
{
	stream.writeInt32 (curve.size ());
	for (int i = 0; i < curve.size (); ++i)
	{
		stream.writeDouble (curve.point (i).hz);
		stream.writeDouble (curve.point (i).db);
	}
	stream.writeInt32 (curve.bandCount ());
	for (int i = 0; i < curve.bandCount (); ++i)
	{
		const Band& b = curve.band (i);
		stream.writeInt32 (static_cast<Steinberg::int32> (b.type));
		stream.writeDouble (b.hz);
		stream.writeDouble (b.db);
		stream.writeDouble (b.q);
		stream.writeInt32 (b.slope);
	}
}

bool readCurve (Steinberg::IBStreamer& stream, Curve& curve, int stateVersion)
{
	Steinberg::int32 n = 0;
	if (!stream.readInt32 (n) || n < 2 || n > Curve::kMaxPoints)
		return false;
	std::vector<double> v;
	v.push_back (-1.0);
	v.push_back (n);
	for (Steinberg::int32 i = 0; i < n * 2; ++i)
	{
		double x = 0.0;
		if (!stream.readDouble (x))
			return false;
		v.push_back (x);
	}
	Steinberg::int32 nb = 0;
	if (stateVersion >= 5 && (!stream.readInt32 (nb) || nb < 0 || nb > Curve::kMaxBands))
		return false;
	v.push_back (nb);
	for (Steinberg::int32 i = 0; i < nb; ++i)
	{
		Steinberg::int32 type = 0, slope = 12;
		double hz = 0, db = 0, q = 1;
		if (!stream.readInt32 (type) || !stream.readDouble (hz) || !stream.readDouble (db) ||
		    !stream.readDouble (q) || !stream.readInt32 (slope))
			return false;
		v.push_back (type);
		v.push_back (hz);
		v.push_back (db);
		v.push_back (q);
		v.push_back (slope);
	}
	return curve.deserialize (v.data (), v.size ());
}

} // namespace BendEQ
