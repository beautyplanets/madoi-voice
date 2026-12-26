// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include <cmath>

namespace Madoi {

//------------------------------------------------------------------------------
// 連続値パラメータの範囲と、正規化値(0〜1)との対応。Processor と Controller の両方で使う。
//  log = true なら対数(周波数など。min > 0 であること)
//------------------------------------------------------------------------------
struct ParamSpec
{
	double min;
	double max;
	double def;
	bool log;

	// 対数の範囲として使えるか(min > 0 かつ max > min)。
	// 線形の範囲(min = 0 など)で対数側の割り算が定数 0 除算として警告(C4723)されないよう、条件で分けてある
	bool logUsable () const { return log && min > 0.0 && max > min; }

	double toPlain (double n) const
	{
		n = n < 0.0 ? 0.0 : (n > 1.0 ? 1.0 : n);
		if (logUsable ())
			return min * std::pow (max / min, n);
		return min + (max - min) * n;
	}
	double toNormalized (double v) const
	{
		v = v < min ? min : (v > max ? max : v);
		if (logUsable ())
			return std::log (v / min) / std::log (max / min);
		const double range = max - min;
		return range > 0.0 ? (v - min) / range : 0.0;
	}
	double clamp (double v) const { return v < min ? min : (v > max ? max : v); }
	double defNormalized () const { return toNormalized (def); }
};

// 選択肢のパラメータ(count 個)の正規化値 ⇔ 番号
inline int normalizedToIndex (double n, int count)
{
	if (count <= 1)
		return 0;
	int i = static_cast<int> (n * (count - 1) + 0.5);
	return i < 0 ? 0 : (i >= count ? count - 1 : i);
}
inline double indexToNormalized (int i, int count)
{
	return count <= 1 ? 0.0 : static_cast<double> (i) / (count - 1);
}

} // namespace Madoi
