// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "samplering.h"

#include <atomic>
#include <mutex>
#include <string>

namespace Madoi {

// Processor → Controller に共有オブジェクトのポインタを渡すメッセージ
static constexpr const char* kMsgShared = "Madoi.Shared";
static constexpr const char* kAttrPtr = "ptr";
static constexpr const char* kAttrPid = "pid";

// Processor の状態の末尾に付ける、画面側の状態の印 "MDUL" と大きさの上限
static constexpr int kUiTailMagic = 0x4C55444D;
static constexpr int kUiTailMaxBytes = 64 * 1024;

//------------------------------------------------------------------------------
// Processor(音声スレッド)と Controller(画面)で共有するもの。
// 寿命は参照カウントで管理する(Processor と Controller が別々のタイミングで破棄されるため)。
//------------------------------------------------------------------------------
class SharedState
{
public:
	static SharedState* create () { return new SharedState (); }

	void addRef () { refs_.fetch_add (1, std::memory_order_relaxed); }
	void release ()
	{
		if (refs_.fetch_sub (1, std::memory_order_acq_rel) == 1)
			delete this;
	}

	SampleRing input;  // 処理前
	SampleRing output; // 処理後(出力ゲイン込み)
	std::atomic<double> sampleRate {48000.0};

	// 出力のピーク(L / R、振幅)
	PeakValue peak[2];

	// プラグインごとの追加の値(ディエッサーの下げ幅など)。使い方は各プラグインで決める
	PeakValue extra[8];

	// 画面側の状態(プリセット名など)のバイト列。Controller が書き、Processor が自分の状態の末尾に入れて保存する。
	// ホストが Controller の状態を保存しない場合でも、プリセット名が残るようにするため
	void setUiState (const std::string& bytes)
	{
		std::lock_guard<std::mutex> lock (uiMutex_);
		uiState_ = bytes;
	}
	std::string uiState () const
	{
		std::lock_guard<std::mutex> lock (uiMutex_);
		return uiState_;
	}

private:
	SharedState () = default;
	~SharedState () = default;

	std::atomic<int> refs_ {1};
	mutable std::mutex uiMutex_;
	std::string uiState_;
};

} // namespace Madoi
