// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "filterdesign.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace BendEQ {

namespace {

using cd = std::complex<double>;

// 倍精度の複素 FFT(設計用。インプレース、inverse のときは 1/N も掛ける)
void fft (std::vector<cd>& a, bool inverse)
{
	const size_t n = a.size ();
	for (size_t i = 1, j = 0; i < n; ++i)
	{
		size_t bit = n >> 1;
		for (; j & bit; bit >>= 1)
			j ^= bit;
		j ^= bit;
		if (i < j)
			std::swap (a[i], a[j]);
	}
	const double pi = 3.14159265358979323846;
	for (size_t len = 2; len <= n; len <<= 1)
	{
		const double ang = 2.0 * pi / static_cast<double> (len) * (inverse ? 1.0 : -1.0);
		const cd wl (std::cos (ang), std::sin (ang));
		for (size_t i = 0; i < n; i += len)
		{
			cd w (1.0, 0.0);
			for (size_t j = 0; j < len / 2; ++j)
			{
				const cd u = a[i + j];
				const cd v = a[i + j + len / 2] * w;
				a[i + j] = u + v;
				a[i + j + len / 2] = u - v;
				w *= wl;
			}
		}
	}
	if (inverse)
	{
		const double s = 1.0 / static_cast<double> (n);
		for (auto& x : a)
			x *= s;
	}
}

} // namespace

int tapsForSampleRate (double sampleRate)
{
	int taps = 8192;
	while (taps < 32768 && sampleRate / taps > 7.0)
		taps *= 2;
	return taps;
}

std::vector<float> designMinimumPhase (const Curve& curve, double sampleRate, int taps)
{
	// ケプストラムの折り返し誤差を抑えるため、設計用の FFT は FIR 長の 4 倍以上にする
	size_t n = 32768;
	while (n < static_cast<size_t> (taps) * 4)
		n *= 2;

	const double lnPerDb = std::log (10.0) / 20.0;

	// 1. 対数振幅(実数・偶関数)
	std::vector<cd> a (n);
	for (size_t k = 0; k <= n / 2; ++k)
	{
		const double hz = static_cast<double> (k) * sampleRate / static_cast<double> (n);
		// 自由カーブは 20Hz 未満 / 20kHz 超を端の値で延長。バンド(ハイパス等)はそのまま続ける
		const double db = curve.evaluateExtended (hz);
		a[k] = cd (db * lnPerDb, 0.0);
		if (k > 0 && k < n / 2)
			a[n - k] = a[k];
	}

	// 2. ケプストラムを因果的に折り返す
	fft (a, true);
	for (size_t i = 1; i < n / 2; ++i)
		a[i] *= 2.0;
	for (size_t i = n / 2 + 1; i < n; ++i)
		a[i] = 0.0;

	// 3. 最小位相スペクトル → インパルス応答
	fft (a, false);
	for (auto& x : a)
		x = std::exp (x);
	fft (a, true);

	// 4. 切り出し + 末尾の窓
	std::vector<float> h (static_cast<size_t> (taps));
	const int fade = std::max (1, taps / 8);
	const double pi = 3.14159265358979323846;
	for (int i = 0; i < taps; ++i)
	{
		double v = a[static_cast<size_t> (i)].real ();
		const int fromEnd = taps - 1 - i;
		if (fromEnd < fade)
			v *= 0.5 - 0.5 * std::cos (pi * fromEnd / fade);
		h[static_cast<size_t> (i)] = static_cast<float> (v);
	}
	return h;
}

std::vector<float> magnitudeResponseDb (const std::vector<float>& taps, double sampleRate,
                                        const std::vector<double>& hz)
{
	// 周波数を細かく取るため、FIR 長の 4 倍以上(最低 65536)に 0 を詰めて FFT する
	size_t n = 65536;
	while (n < taps.size () * 4)
		n *= 2;
	std::vector<cd> a (n);
	for (size_t i = 0; i < taps.size (); ++i)
		a[i] = cd (taps[i], 0.0);
	fft (a, false);

	std::vector<float> out (hz.size ());
	for (size_t i = 0; i < hz.size (); ++i)
	{
		const double pos = hz[i] * static_cast<double> (n) / sampleRate;
		size_t k0 = static_cast<size_t> (pos);
		if (k0 >= n / 2)
			k0 = n / 2 - 1;
		const double f = std::min (1.0, pos - static_cast<double> (k0));
		const double m = std::abs (a[k0]) * (1.0 - f) + std::abs (a[k0 + 1]) * f;
		out[i] = static_cast<float> (20.0 * std::log10 (std::max (m, 1e-9)));
	}
	return out;
}

} // namespace BendEQ
