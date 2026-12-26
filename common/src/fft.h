// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include <vector>

namespace Madoi {

// 2 のべき乗サイズの複素 FFT(基数 2、インプレース)。外部ライブラリ不使用。
class FFT
{
public:
	void init (int size);
	int size () const { return n_; }

	// re / im は size() 要素。結果も同じ配列に入る。
	void forward (float* re, float* im) const;

private:
	int n_ = 0;
	std::vector<int> rev_;
	std::vector<float> cos_;
	std::vector<float> sin_;
};

} // namespace Madoi
