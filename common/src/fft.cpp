// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "fft.h"

#include <cmath>
#include <utility>

namespace Madoi {

void FFT::init (int size)
{
	if (size == n_)
		return;
	n_ = size;

	int bits = 0;
	while ((1 << bits) < n_)
		++bits;

	rev_.assign (n_, 0);
	for (int i = 0; i < n_; ++i)
	{
		int r = 0;
		for (int b = 0; b < bits; ++b)
			if (i & (1 << b))
				r |= 1 << (bits - 1 - b);
		rev_[i] = r;
	}

	const double pi = 3.14159265358979323846;
	cos_.resize (n_ / 2);
	sin_.resize (n_ / 2);
	for (int k = 0; k < n_ / 2; ++k)
	{
		const double a = 2.0 * pi * k / n_;
		cos_[k] = static_cast<float> (std::cos (a));
		sin_[k] = static_cast<float> (std::sin (a));
	}
}

void FFT::forward (float* re, float* im) const
{
	const int n = n_;
	for (int i = 0; i < n; ++i)
	{
		const int j = rev_[i];
		if (i < j)
		{
			std::swap (re[i], re[j]);
			std::swap (im[i], im[j]);
		}
	}

	for (int len = 2; len <= n; len <<= 1)
	{
		const int half = len >> 1;
		const int step = n / len;
		for (int i = 0; i < n; i += len)
		{
			for (int j = 0; j < half; ++j)
			{
				const float wr = cos_[j * step];
				const float wi = -sin_[j * step];
				const int a = i + j;
				const int b = a + half;
				const float tr = re[b] * wr - im[b] * wi;
				const float ti = re[b] * wi + im[b] * wr;
				re[b] = re[a] - tr;
				im[b] = im[a] - ti;
				re[a] += tr;
				im[a] += ti;
			}
		}
	}
}

} // namespace Madoi
