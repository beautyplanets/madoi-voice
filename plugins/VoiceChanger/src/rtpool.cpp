// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "rtpool.h"

#include <cstring>
#include <new>

namespace VoiceChanger {

namespace {
thread_local RtPool* gCurrent = nullptr;
constexpr size_t kAlign = 16;
constexpr size_t kHeader = 16; // 返すときに大きさの組を知るため、各ブロックの前に置く
} // namespace

void RtPool::prepare (size_t bytes)
{
	mem_.reset (new std::byte[bytes + kAlign]);
	std::memset (mem_.get (), 0, bytes + kAlign); // 初めて触るときの待ちも先に済ませる
	size_ = bytes;
	used_ = 0;
	misses_ = 0;
	for (auto& f : free_)
		f = nullptr;
}

void* RtPool::take (size_t bytes)
{
	size_t cls = 5; // 最小 32 バイト
	while (cls < kClasses && (size_t {1} << cls) < bytes)
		++cls;
	if (cls >= kClasses)
	{
		++misses_;
		return nullptr;
	}
	if (Block* b = free_[cls])
	{
		free_[cls] = b->next;
		return b + 1;
	}
	static_assert (sizeof (Block) == kHeader);
	const size_t need = kHeader + (size_t {1} << cls);
	if (used_ + need > size_)
	{
		++misses_;
		return nullptr;
	}
	const size_t base = reinterpret_cast<size_t> (mem_.get ());
	const size_t start = (base + kAlign - 1) & ~(kAlign - 1);
	Block* b = reinterpret_cast<Block*> (start + used_);
	used_ += need;
	b->cls = cls;
	return b + 1;
}

void RtPool::give (void* block)
{
	Block* b = static_cast<Block*> (block) - 1;
	b->next = free_[b->cls];
	free_[b->cls] = b;
}

RtPool::Scope::Scope (RtPool& pool) : prev_ (gCurrent)
{
	gCurrent = &pool;
}

RtPool::Scope::~Scope ()
{
	gCurrent = prev_;
}

RtPool* RtPool::current ()
{
	return gCurrent;
}

} // namespace VoiceChanger

//------------------------------------------------------------------------------
// この DLL の中の配列の確保。先頭の 16 バイトに、渡した置き場(通常の確保なら nullptr)を書いておき、
// どのスレッドから返されても正しい所へ戻す
//------------------------------------------------------------------------------
void* operator new[] (std::size_t bytes)
{
	using VoiceChanger::RtPool;
	const std::size_t total = bytes + 16;
	RtPool* pool = RtPool::current ();
	void* p = pool ? pool->take (total) : nullptr;
	if (!p)
	{
		pool = nullptr;
		p = ::operator new (total);
	}
	*static_cast<RtPool**> (p) = pool;
	return static_cast<char*> (p) + 16;
}

void operator delete[] (void* ptr) noexcept
{
	using VoiceChanger::RtPool;
	if (!ptr)
		return;
	void* p = static_cast<char*> (ptr) - 16;
	if (RtPool* pool = *static_cast<RtPool**> (p))
		pool->give (p);
	else
		::operator delete (p);
}

void operator delete[] (void* ptr, std::size_t) noexcept
{
	operator delete[] (ptr);
}
