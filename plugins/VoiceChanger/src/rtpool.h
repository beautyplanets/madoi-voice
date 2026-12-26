// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

// 音声処理中のメモリ確保をなくすための置き場。
// WORLD は処理のたびに new[] / delete[] を呼ぶ。OS のメモリ確保は待たされることがあり、音切れの原因になるので、
// 先に確保した場所から渡す(rtpool.cpp で、この DLL の operator new[] / delete[] を置き換えている)。

#include <cstddef>
#include <memory>

namespace VoiceChanger {

class RtPool
{
public:
	// 場所を確保する。前に渡した分がすべて返ってから呼ぶこと
	void prepare (size_t bytes);
	// 足りないときは nullptr(呼び出し側が通常の確保に切り替える)
	void* take (size_t bytes);
	void give (void* block);

	size_t usedBytes () const { return used_; }
	int misses () const { return misses_; } // 足りずに通常の確保へ回った回数

	// この範囲の間だけ、このスレッドの new[] を置き場から渡す
	class Scope
	{
	public:
		explicit Scope (RtPool& pool);
		~Scope ();
		Scope (const Scope&) = delete;
		Scope& operator= (const Scope&) = delete;

	private:
		RtPool* prev_;
	};
	static RtPool* current ();

private:
	static constexpr int kClasses = 32; // 大きさは 2 のべきにそろえ、同じ大きさどうしで使い回す
	struct Block
	{
		Block* next;
		size_t cls;
	};
	std::unique_ptr<std::byte[]> mem_;
	size_t size_ = 0, used_ = 0;
	Block* free_[kClasses] = {};
	int misses_ = 0;
};

} // namespace VoiceChanger
