// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 音の中心: 直近の音程の平均。ビブラートで揺れても、スケールの音の選び方が隣の音と行き来しないようにする。
// MadoiTune と MadoiHarmony で共通。独自実装
#pragma once

#include <algorithm>
#include <cmath>

namespace Tune {

constexpr double kCenterMs = 180.0;   // 音の中心を求める長さ(ビブラートの 1 周期くらい)
constexpr double kNewNote = 1.2;      // 中心からこれだけ離れたら(半音)、新しい音の候補
constexpr int kNewNoteConfirm = 3;    // それが続いた回数で、新しい音に切り替える
constexpr int kSteady = 6;            // 半音など近い音へ移ったとき: この回数だけ音程が落ち着いていて、
constexpr double kSteadyRange = 0.25; //   その幅がこれ以下で、
constexpr double kSteadyAway = 0.3;   //   中心からこれ以上離れていたら、新しい音とみなす(ビブラートでは当てはまらない)

class NoteCenter
{
public:
	void prepare (double hopMs) { len_ = std::clamp (static_cast<int> (std::lround (kCenterMs / hopMs)), 4, kMax); reset (); }
	void reset () { count_ = away_ = 0; newNote_ = false; }
	double push (double note);              // 新しい音程(MIDI、小数)を足して、中心を返す
	bool newNote () const { return newNote_; } // 直前の push で、新しい音とみなした

private:
	static constexpr int kMax = 24;
	double hist_[kMax] {};
	int count_ = 0, len_ = 17;
	int away_ = 0; // 中心から大きく離れた回数(続いたら新しい音とみなす)
	bool newNote_ = false;
};

inline double NoteCenter::push (double note)
{
	auto mean = [this] {
		double s = 0.0;
		for (int i = 0; i < count_; ++i)
			s += hist_[i];
		return s / count_;
	};
	newNote_ = false;
	// 新しい音に移ったら、前の音の分を捨てる
	away_ = count_ > 0 && std::fabs (note - mean ()) > kNewNote ? away_ + 1 : 0;
	if (away_ >= kNewNoteConfirm)
	{
		const int keep = std::min (count_, kNewNoteConfirm - 1);
		std::copy (hist_ + count_ - keep, hist_ + count_, hist_);
		count_ = keep;
		away_ = 0;
		newNote_ = true; // 寄せる先も選び直す
	}
	if (count_ >= len_)
	{
		std::copy (hist_ + 1, hist_ + count_, hist_);
		--count_;
	}
	hist_[count_++] = note;
	if (count_ > kSteady)
	{
		const double* last = hist_ + count_ - kSteady;
		const auto mm = std::minmax_element (last, last + kSteady);
		if (*mm.second - *mm.first < kSteadyRange && std::fabs (0.5 * (*mm.first + *mm.second) - mean ()) > kSteadyAway)
		{
			std::copy (last, last + kSteady, hist_);
			count_ = kSteady;
			newNote_ = true;
		}
	}
	return mean ();
}

} // namespace Tune
