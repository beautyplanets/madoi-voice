// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

//------------------------------------------------------------------------------
// AutoAdapt 連携(キーの受け渡し)
//  AutoAdapt(キーを判定するプラグイン)が判定したキーを、同じ PC の他のプラグイン(Harmony など)へ渡す。
//  OBS では各プラグインが同じプロセスにいるとは限らないので、名前付き共有メモリ "Local\MadoiAutoAdapt" を使う。
//  書く側は 1 つ(AutoAdapt)、読む側はいくつでもよい。
//
//  中身(AutoAdaptShared、リトルエンディアン、64 バイト)
//   magic    'MAKY'(0x59414B4D)
//   version  1(旧名 AutoKey のときと同じ並び。共有メモリの名前だけ変えたので、AutoAdapt・Tune・Harmony は同時に更新する)
//   seq      書いている間は奇数、書き終えたら偶数(読む側は前後で同じ偶数なら採用する)
//   valid    1 = キーが決まっている、0 = 未判定(判定中・無音が続いたなど)
//   tonic    主音 0 = C 〜 11 = B
//   mode     0 = メジャー、1 = マイナー
//   state    0 = 未判定、1 = 判定して自動で適用中、2 = 利用者が AutoAdapt で手動確定
//            (AutoAdapt 仕様 v0.2 の「有効状態」。確信度とスケールの種類は渡さない = AutoAdapt の画面だけで使う)
//   tickMs   最後に書いた時刻(GetTickCount64)。読む側は 3 秒より古ければ未判定として扱う
//             (AutoAdapt が外された・OBS のシーンから消えた ときに、古いキーでハモり続けないため)
//   owner    書き手の印(上位 32 ビット = プロセス ID、下位 32 ビット = 実体の番号)。0 = 書き手なし
//            複数の AutoAdapt が置かれたときは先勝ち(AutoAdapt 仕様 v0.6 4.4)。先の書き手が 3 秒以内に書いていれば、
//            あとから来た方は書かない。先の書き手が止まる(release)か 3 秒書かなくなれば、あとの方が引き継ぐ
//            予備の領域に足した項目なので version は 1 のまま(古い受け手はこの項目を読まずに動く)
//   reason   キーを渡していないときの理由。0 = 未判定(判定結果がまだ無い: 待機・分析中・止まっている)、
//            1 = 判定不可(判定したが確信度がしきい値未満で、適用できる結果にならなかった)。state が 0 のときだけ意味を持つ
//            受け手は画面で「未判定」と「判定不可」を分けて出す(AutoAdapt 仕様 v0.8)。予備の領域に足した項目で version は 1 のまま
//
//  版の決まり(AutoAdapt 仕様 v0.6): 項目を足すときは予備の領域を使い version は上げない。
//  今の項目の意味や位置を変えるときだけ version を上げる(古い受け手は「AutoAdapt なし」= 未判定になり、壊れない)
//------------------------------------------------------------------------------

#include <cstddef>
#include <cstdint>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace Madoi {

struct AutoAdaptShared
{
	uint32_t magic;
	uint32_t version;
	volatile uint32_t seq;
	int32_t valid;
	int32_t tonic;
	int32_t mode;
	int32_t state;
	int32_t reserved0;
	uint64_t tickMs;
	volatile int64_t owner; // 書き手の印(0 = なし)
	int32_t reason;         // キーを渡していないときの理由(0 = 未判定、1 = 判定不可)
	uint8_t reserved[12];
};
static_assert (sizeof (AutoAdaptShared) == 64, "AutoAdaptShared must be 64 bytes");
static_assert (offsetof (AutoAdaptShared, owner) == 40, "owner must stay at offset 40 (8-byte aligned)");
static_assert (offsetof (AutoAdaptShared, reason) == 48, "reason must stay at offset 48");
static constexpr int kAutoAdaptReasonNotYet = 0; // 未判定
static constexpr int kAutoAdaptReasonUnable = 1; // 判定不可

static constexpr uint32_t kAutoAdaptMagic = 0x59414B4Du; // 'MAKY'
static constexpr uint32_t kAutoAdaptVersion = 1;
static constexpr uint64_t kAutoAdaptStaleMs = 3000;
#define MADOI_AUTOADAPT_MAPPING_NAME L"Local\\MadoiAutoAdapt"

struct AutoAdaptState
{
	bool valid = false; // 決まったキーがある
	int tonic = 0;
	int mode = 0;       // 0 = メジャー、1 = マイナー
	int state = 0;      // 0 = 未判定、1 = 自動で適用中、2 = AutoAdapt で手動確定
	int reason = 0;     // state が 0 のときの理由(kAutoAdaptReasonNotYet / kAutoAdaptReasonUnable)
	bool linked = false; // AutoAdapt の共有メモリが見つかった(AutoAdapt がいる)
};

#ifdef _WIN32
//------------------------------------------------------------------------------
// 読む側。オーディオスレッドから呼んでよい(メモリを読むだけ。共有メモリを開き直すのは 1 秒に 1 回まで)
//------------------------------------------------------------------------------
class AutoAdaptReader
{
public:
	~AutoAdaptReader () { close (); }

	AutoAdaptState read ()
	{
		AutoAdaptState st;
		const uint64_t now = GetTickCount64 ();
		if (!view_)
		{
			if (now - lastTry_ < 1000)
				return st;
			lastTry_ = now;
			map_ = OpenFileMappingW (FILE_MAP_READ, FALSE, MADOI_AUTOADAPT_MAPPING_NAME);
			if (!map_)
				return st;
			view_ = static_cast<const AutoAdaptShared*> (MapViewOfFile (map_, FILE_MAP_READ, 0, 0, sizeof (AutoAdaptShared)));
			if (!view_)
			{
				close ();
				return st;
			}
		}
		if (view_->magic != kAutoAdaptMagic || view_->version != kAutoAdaptVersion)
			return st;
		st.linked = true;
		for (int retry = 0; retry < 4; ++retry)
		{
			const uint32_t s0 = view_->seq;
			if (s0 & 1u)
				continue;
			MemoryBarrier ();
			const int32_t valid = view_->valid, tonic = view_->tonic, mode = view_->mode, state = view_->state, reason = view_->reason;
			const uint64_t tick = view_->tickMs;
			MemoryBarrier ();
			if (view_->seq != s0)
				continue;
			st.valid = valid != 0 && tonic >= 0 && tonic < 12 && (mode == 0 || mode == 1) && now - tick <= kAutoAdaptStaleMs;
			st.tonic = tonic;
			st.mode = mode;
			st.state = st.valid ? (state == 2 ? 2 : 1) : 0;
			// 判定不可は、AutoAdapt が生きていて(古くない)キーを渡していないときだけ。古い・止まったときは未判定
			st.reason = !st.valid && now - tick <= kAutoAdaptStaleMs && reason == kAutoAdaptReasonUnable ? kAutoAdaptReasonUnable
			                                                                                           : kAutoAdaptReasonNotYet;
			break;
		}
		return st;
	}

private:
	void close ()
	{
		if (view_)
			UnmapViewOfFile (view_);
		if (map_)
			CloseHandle (map_);
		view_ = nullptr;
		map_ = nullptr;
	}
	HANDLE map_ = nullptr;
	const AutoAdaptShared* view_ = nullptr;
	uint64_t lastTry_ = 0;
};

//------------------------------------------------------------------------------
// 書く側(AutoAdapt が使う。試験用にも使える)
//------------------------------------------------------------------------------
class AutoAdaptWriter
{
public:
	AutoAdaptWriter ()
	{
		static volatile LONG counter = 0;
		const uint32_t id = static_cast<uint32_t> (InterlockedIncrement (&counter));
		me_ = static_cast<int64_t> ((static_cast<uint64_t> (GetCurrentProcessId ()) << 32) | id);
	}
	~AutoAdaptWriter ()
	{
		release ();
		if (view_)
			UnmapViewOfFile (view_);
		if (map_)
			CloseHandle (map_);
	}
	bool open ()
	{
		if (view_)
			return true;
		map_ = CreateFileMappingW (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof (AutoAdaptShared),
		                           MADOI_AUTOADAPT_MAPPING_NAME);
		if (!map_)
			return false;
		const bool existed = GetLastError () == ERROR_ALREADY_EXISTS;
		view_ = static_cast<AutoAdaptShared*> (MapViewOfFile (map_, FILE_MAP_WRITE, 0, 0, sizeof (AutoAdaptShared)));
		if (!view_)
			return false;
		if (!existed)
		{
			view_->magic = kAutoAdaptMagic;
			view_->version = kAutoAdaptVersion;
		}
		return true;
	}
	// 判定のたびに(決まっていなくても)、少なくとも 1 秒に 1 回呼ぶ。呼ばれなくなると 3 秒で読む側は未判定になる
	//  state: 0 = 未判定(tonic / mode は無視される)、1 = 自動で適用中、2 = 手動確定
	//  確信度がしきい値未満で適用しないときは 0 で呼び、reason に kAutoAdaptReasonUnable を渡す
	//  ほかの AutoAdapt が書き手になっているときは書かずに false を返す(blocked () が true になる)
	bool publish (int state, int tonic, int mode, int reason = kAutoAdaptReasonNotYet)
	{
		if (!view_)
			return false;
		if (!claim ())
		{
			blocked_ = true;
			return false;
		}
		blocked_ = false;
		write (state, tonic, mode, state != 0 ? kAutoAdaptReasonNotYet : reason);
		return true;
	}
	// 書くのをやめる(処理を止めたとき)。自分が書き手なら未判定を書いて書き手を空ける(あとの AutoAdapt がすぐ引き継げる)
	void release ()
	{
		blocked_ = false;
		if (!view_ || view_->owner != me_)
			return;
		write (0, 0, 0, kAutoAdaptReasonNotYet);
		InterlockedCompareExchange64 (reinterpret_cast<volatile LONG64*> (&view_->owner), 0, me_);
	}
	// ほかの AutoAdapt が書いているため、書けなかった
	bool blocked () const { return blocked_; }

private:
	// 書き手になれるか(なれたら true)。自分が書き手か、書き手がいない・3 秒書いていないときに取る
	bool claim ()
	{
		const int64_t cur = view_->owner;
		if (cur == me_)
			return true;
		const bool stale = GetTickCount64 () - view_->tickMs > kAutoAdaptStaleMs;
		if (cur != 0 && !stale)
			return false;
		return InterlockedCompareExchange64 (reinterpret_cast<volatile LONG64*> (&view_->owner), me_, cur) == cur;
	}
	void write (int state, int tonic, int mode, int reason)
	{
		view_->magic = kAutoAdaptMagic;
		view_->version = kAutoAdaptVersion;
		view_->seq = view_->seq + 1; // 奇数 = 書いている
		MemoryBarrier ();
		view_->valid = state != 0 ? 1 : 0;
		view_->state = state;
		view_->tonic = tonic;
		view_->mode = mode;
		view_->reason = reason;
		view_->tickMs = GetTickCount64 ();
		MemoryBarrier ();
		view_->seq = view_->seq + 1;
	}

	HANDLE map_ = nullptr;
	AutoAdaptShared* view_ = nullptr;
	int64_t me_ = 0;
	bool blocked_ = false;
};
#endif

} // namespace Madoi
