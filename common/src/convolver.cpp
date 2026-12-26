// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "convolver.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Madoi {

FilterKernel* FilterKernel::create (const std::vector<float>& taps, double sampleRate)
{
	constexpr int B = Convolver::kBlock;
	constexpr int N = 2 * B;
	auto* k = new FilterKernel ();
	k->sampleRate = sampleRate;
	k->partitions = std::max (1, static_cast<int> ((taps.size () + B - 1) / B));
	k->spectra.assign (static_cast<size_t> (k->partitions) * Convolver::kBins, {0.0f, 0.0f});

	FFT fft;
	fft.init (N);
	std::vector<float> re (N), im (N);
	for (int p = 0; p < k->partitions; ++p)
	{
		std::fill (re.begin (), re.end (), 0.0f);
		std::fill (im.begin (), im.end (), 0.0f);
		for (int i = 0; i < B; ++i)
		{
			const size_t idx = static_cast<size_t> (p) * B + i;
			if (idx < taps.size ())
				re[i] = taps[idx];
		}
		fft.forward (re.data (), im.data ());
		std::complex<float>* dst = &k->spectra[static_cast<size_t> (p) * Convolver::kBins];
		for (int b = 0; b < Convolver::kBins; ++b)
			dst[b] = {re[b], im[b]};
	}
	return k;
}

Convolver::~Convolver ()
{
	delete cur_;
	delete old_;
	delete retired_;
}

void Convolver::prepare (double sampleRate, int maxPartitions)
{
	sampleRate_ = sampleRate;
	maxPartitions_ = std::max (1, maxPartitions);
	fadeBlocks_ = std::max (1, static_cast<int> (std::ceil (kFadeSec * sampleRate / kBlock)));

	fft_.init (2 * kBlock);
	re_.assign (2 * kBlock, 0.0f);
	im_.assign (2 * kBlock, 0.0f);
	acc_.assign (2 * kBins, 0.0f);
	for (auto& c : ch_)
	{
		c.input.assign (kBlock, 0.0f);
		c.prev.assign (kBlock, 0.0f);
		c.output.assign (kBlock, 0.0f);
		c.fdl.assign (static_cast<size_t> (maxPartitions_) * kBins, {0.0f, 0.0f});
		c.wetNew.assign (kBlock, 0.0f);
		c.wetOld.assign (kBlock, 0.0f);
	}
	prepared_ = true;
	reset ();
}

void Convolver::reset ()
{
	for (auto& c : ch_)
	{
		std::fill (c.input.begin (), c.input.end (), 0.0f);
		std::fill (c.prev.begin (), c.prev.end (), 0.0f);
		std::fill (c.output.begin (), c.output.end (), 0.0f);
		std::fill (c.fdl.begin (), c.fdl.end (), std::complex<float> (0.0f, 0.0f));
	}
	pos_ = 0;
	head_ = 0;
	// 途中だったクロスフェードは終わらせる
	if (old_)
	{
		delete retired_;
		retired_ = old_;
		old_ = nullptr;
	}
	fadePos_ = 0;
}

void Convolver::setKernelImmediate (FilterKernel* kernel)
{
	delete cur_;
	delete old_;
	delete retired_;
	cur_ = kernel;
	old_ = nullptr;
	retired_ = nullptr;
	fadePos_ = 0;
}

bool Convolver::startCrossfade (FilterKernel* kernel)
{
	if (!kernel || !canAcceptKernel () || kernel->partitions > maxPartitions_)
		return false;
	if (!cur_)
	{
		cur_ = kernel; // 比べる相手が無い(初回)
		return true;
	}
	old_ = cur_;
	cur_ = kernel;
	fadePos_ = 0;
	return true;
}

// FDL(入力スペクトルの履歴)とフィルタの積和 → 逆 FFT → 後半 kBlock サンプルが出力
void Convolver::convolve (int channel, const FilterKernel* kernel, float* dst)
{
	Channel& c = ch_[channel];
	std::fill (acc_.begin (), acc_.end (), 0.0f);
	float* accRe = acc_.data ();
	float* accIm = acc_.data () + kBins;

	const int parts = std::min (kernel->partitions, maxPartitions_);
	for (int p = 0; p < parts; ++p)
	{
		int slot = head_ - p;
		if (slot < 0)
			slot += maxPartitions_;
		const std::complex<float>* x = &c.fdl[static_cast<size_t> (slot) * kBins];
		const std::complex<float>* h = &kernel->spectra[static_cast<size_t> (p) * kBins];
		for (int b = 0; b < kBins; ++b)
		{
			const float xr = x[b].real (), xi = x[b].imag ();
			const float hr = h[b].real (), hi = h[b].imag ();
			accRe[b] += xr * hr - xi * hi;
			accIm[b] += xr * hi + xi * hr;
		}
	}

	// 逆 FFT(共役をとって順 FFT → 実部 / N)
	const int N = 2 * kBlock;
	for (int b = 0; b < kBins; ++b)
	{
		re_[b] = accRe[b];
		im_[b] = -accIm[b];
	}
	for (int b = 1; b < kBlock; ++b)
	{
		re_[N - b] = accRe[b];
		im_[N - b] = accIm[b]; // conj(conj(X)) = X
	}
	fft_.forward (re_.data (), im_.data ());
	const float s = 1.0f / static_cast<float> (N);
	for (int i = 0; i < kBlock; ++i)
		dst[i] = re_[kBlock + i] * s;
}

void Convolver::processBlock (int numChannels, bool bypass)
{
	// バイパスのフェード(ブロック内で直線的に変化)
	const float step = 1.0f / static_cast<float> (fadeBlocks_);
	const float wet0 = wetGain_;
	float wet1 = bypass ? wet0 - step : wet0 + step;
	wet1 = std::max (0.0f, std::min (1.0f, wet1));
	wetGain_ = wet1;

	// フィルタ差し替えのフェード
	const float k0 = old_ ? static_cast<float> (fadePos_) / fadeBlocks_ : 1.0f;
	const float k1 = old_ ? static_cast<float> (fadePos_ + 1) / fadeBlocks_ : 1.0f;

	for (int c = 0; c < numChannels; ++c)
	{
		Channel& ch = ch_[c];

		// 入力 [前のブロック | 今のブロック] を FFT して FDL に入れる
		for (int i = 0; i < kBlock; ++i)
		{
			re_[i] = ch.prev[i];
			re_[kBlock + i] = ch.input[i];
		}
		std::fill (im_.begin (), im_.end (), 0.0f);
		fft_.forward (re_.data (), im_.data ());
		std::complex<float>* slot = &ch.fdl[static_cast<size_t> (head_) * kBins];
		for (int b = 0; b < kBins; ++b)
			slot[b] = {re_[b], im_[b]};

		const bool needWet = cur_ != nullptr && (wet0 > 0.0f || wet1 > 0.0f);
		if (needWet)
		{
			convolve (c, cur_, ch.wetNew.data ());
			if (old_)
				convolve (c, old_, ch.wetOld.data ());
		}

		for (int i = 0; i < kBlock; ++i)
		{
			const float t = (i + 1) / static_cast<float> (kBlock);
			const float dry = ch.input[i];
			float wet = dry;
			if (needWet)
			{
				wet = ch.wetNew[i];
				if (old_)
				{
					const float g = k0 + (k1 - k0) * t;
					wet = ch.wetOld[i] * (1.0f - g) + wet * g;
				}
			}
			const float a = wet0 + (wet1 - wet0) * t;
			ch.output[i] = dry + (wet - dry) * a;
		}

		std::copy (ch.input.begin (), ch.input.end (), ch.prev.begin ());
	}

	// 使っていないチャンネルも履歴は進めておく(チャンネル数が変わったときのため)
	for (int c = numChannels; c < kMaxChannels; ++c)
	{
		Channel& ch = ch_[c];
		std::complex<float>* slot = &ch.fdl[static_cast<size_t> (head_) * kBins];
		std::fill (slot, slot + kBins, std::complex<float> (0.0f, 0.0f));
		std::fill (ch.prev.begin (), ch.prev.end (), 0.0f);
	}

	if (++head_ >= maxPartitions_)
		head_ = 0;

	if (old_ && ++fadePos_ >= fadeBlocks_)
	{
		retired_ = old_; // 破棄は音声スレッド以外で
		old_ = nullptr;
		fadePos_ = 0;
	}
}

} // namespace Madoi
