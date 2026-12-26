// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include <atomic>
#include <cstdint>
#include <memory>

namespace Madoi {

//------------------------------------------------------------------------------
// 音声スレッド(書き手 1)→ GUI スレッド(読み手 1)へ、モノラル化した波形を渡す
// リングバッファ。ロックもメモリ確保もしないので、音声スレッドから安全に呼べる。
// 読み手が追いつけなかった場合は、上書きされた区間を読まずに捨てる(表示が 1 フレーム飛ぶだけ)。
//------------------------------------------------------------------------------
class SampleRing
{
public:
	static constexpr uint32_t kCapacity = 1u << 17; // 131072 サンプル(192kHz で約 0.68 秒)
	static constexpr uint32_t kMask = kCapacity - 1;
	static constexpr uint32_t kMaxRead = kCapacity / 2;

	SampleRing () : buffer_ (new std::atomic<float>[kCapacity])
	{
		for (uint32_t i = 0; i < kCapacity; ++i)
			buffer_[i].store (0.0f, std::memory_order_relaxed);
	}

	// 音声スレッド専用。l / r のどちらかが nullptr ならそのチャンネルは無音扱い。
	template <typename T>
	void push (const T* l, const T* r, int32_t n)
	{
		if (n <= 0)
			return;
		uint64_t pos = writePos_.load (std::memory_order_relaxed);
		for (int32_t i = 0; i < n; ++i)
		{
			float v;
			if (l && r)
				v = static_cast<float> ((static_cast<double> (l[i]) + r[i]) * 0.5);
			else if (l)
				v = static_cast<float> (l[i]);
			else if (r)
				v = static_cast<float> (r[i]);
			else
				v = 0.0f;
			buffer_[(pos + i) & kMask].store (v, std::memory_order_relaxed);
		}
		writePos_.store (pos + static_cast<uint64_t> (n), std::memory_order_release);
	}

	// これまでに書かれた総サンプル数
	uint64_t writePos () const { return writePos_.load (std::memory_order_acquire); }

	// end(writePos() 以下)で終わる直近 count サンプルを dst に読む。
	// 読んでいる最中に上書きされた場合は false。
	bool read (uint64_t end, float* dst, uint32_t count) const
	{
		if (count > kMaxRead)
			return false;
		uint32_t zeros = 0;
		if (end < count)
			zeros = static_cast<uint32_t> (count - end);
		for (uint32_t i = 0; i < zeros; ++i)
			dst[i] = 0.0f;
		const uint64_t start = end - (count - zeros);
		for (uint32_t i = zeros; i < count; ++i)
			dst[i] = buffer_[(start + (i - zeros)) & kMask].load (std::memory_order_relaxed);
		const uint64_t now = writePos_.load (std::memory_order_acquire);
		return now - start <= kCapacity;
	}

private:
	std::unique_ptr<std::atomic<float>[]> buffer_;
	std::atomic<uint64_t> writePos_ {0};
};

// 音声スレッドが最大値で更新し、GUI が読むたびに 0 に戻す値(ピークなど)
class PeakValue
{
public:
	void update (float v)
	{
		float cur = value_.load (std::memory_order_relaxed);
		while (v > cur && !value_.compare_exchange_weak (cur, v, std::memory_order_relaxed))
		{
		}
	}
	float take () { return value_.exchange (0.0f, std::memory_order_relaxed); }
	float peek () const { return value_.load (std::memory_order_relaxed); }

private:
	std::atomic<float> value_ {0.0f};
};

} // namespace Madoi
