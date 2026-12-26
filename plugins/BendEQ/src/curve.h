// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include <vector>

namespace Steinberg { class IBStreamer; }

namespace BendEQ {

struct CurvePoint
{
	double hz = 1000.0;
	double db = 0.0;
};

// パラメトリック EQ のバンド(アナログ型の特性をそのまま使う)
enum class BandType : int
{
	Peak = 0,      // ピーキング(gain, Q)
	LowShelf = 1,  // ローシェルフ(gain, Q)
	HighShelf = 2, // ハイシェルフ(gain, Q)
	HighPass = 3,  // ハイパス(slope: 6〜48dB/oct、Butterworth)
	LowPass = 4,   // ローパス(同上)
};

struct Band
{
	BandType type = BandType::Peak;
	double hz = 1000.0;
	double db = 0.0;  // HighPass / LowPass では使わない
	double q = 1.0;   // HighPass / LowPass では使わない
	int slope = 12;   // HighPass / LowPass のみ(dB/oct)

	bool isFilter () const { return type == BandType::HighPass || type == BandType::LowPass; }
	bool operator== (const Band& o) const
	{
		return type == o.type && hz == o.hz && db == o.db && q == o.q && slope == o.slope;
	}
	bool operator!= (const Band& o) const { return !(*this == o); }
};

//------------------------------------------------------------------------------
// EQ カーブ = 自由な点のカーブ(行き過ぎない 3 次補間 PCHIP)+ バンドの特性の合計
//  - 横軸は対数周波数を 0〜1 に正規化した t(20Hz → 0、20kHz → 1)、縦軸は dB
//  - 両端(20Hz / 20kHz)の点は常にあり、削除できず、横にも動かない
//  - 点は周波数順に並び、隣の点を越えられない(y = f(x) を保つ)
//  - 点と点の間の値は、必ず両側の点の値の間に収まる(点より上・下に膨らまない)
//  - 自由な点のカーブは ±kMaxDb で頭打ち。全体は kMinTotalDb〜kMaxDb に収める
//    (下側を広く取るのは、ハイパス等でしっかり削れるようにするため)
//------------------------------------------------------------------------------
class Curve
{
public:
	static constexpr double kMinHz = 20.0;
	static constexpr double kMaxHz = 20000.0;
	static constexpr double kMaxDb = 30.0;
	static constexpr int kMaxPoints = 64;
	static constexpr double kMinGapT = 0.004; // 隣の点との最小間隔(t 単位。約 0.04 オクターブ)
	static constexpr double kMinTotalDb = -60.0;
	static constexpr int kMaxBands = 16;
	static constexpr double kMinQ = 0.1;
	static constexpr double kMaxQ = 20.0;

	Curve ();

	int size () const { return static_cast<int> (pts_.size ()); }
	const CurvePoint& point (int i) const { return pts_[i]; }
	bool isEndpoint (int i) const { return i == 0 || i == size () - 1; }

	static double hzToT (double hz);
	static double tToHz (double t);

	// 全体の値(自由な点のカーブ + バンド)。20Hz〜20kHz の範囲
	double evaluate (double hz) const;
	double evaluateT (double t) const;
	// 0Hz〜ナイキストまで使える版(フィルタ設計用。範囲外の自由カーブは端の値で延長)
	double evaluateExtended (double hz) const;
	// 自由な点のカーブだけ / バンドの合計だけ
	double splineAt (double hz) const;
	double bandSum (double hz) const;

	// バンド
	int bandCount () const { return static_cast<int> (bands_.size ()); }
	const Band& band (int i) const { return bands_[i]; }
	int addBand (const Band& b); // 追加した番号(いっぱいなら -1)
	bool removeBand (int i);
	void setBand (int i, const Band& b);
	static Band clampBand (const Band& b);
	static double bandDb (const Band& b, double hz); // 1 バンドの特性(dB)

	// 点を追加して、その番号を返す(追加できなければ -1)
	int insert (double hz, double db);
	// 端点以外を削除
	bool remove (int index);
	// 点を動かす。周波数は隣の点の間に、dB は ±kMaxDb に収める。端点は周波数を変えない。
	void move (int index, double hz, double db);

	void reset ();

	// 保存・受け渡し用:
	//   [-1, 点数, hz0, db0, ..., バンド数, type, hz, db, q, slope, ...]
	//   先頭が -1 でなければ旧形式 [hz0, db0, hz1, db1, ...]
	std::vector<double> serialize () const;
	bool deserialize (const double* data, size_t count);

	bool operator== (const Curve& other) const;
	bool operator!= (const Curve& other) const { return !(*this == other); }

private:
	void rebuild ();
	double splineT (double t) const;

	std::vector<CurvePoint> pts_;
	std::vector<Band> bands_;
	std::vector<double> t_; // 各点の t
	std::vector<double> m_; // 各点の傾き(dB / t)
};

// A/B の 2 本のカーブと、どちらを使っているか
struct CurveSet
{
	Curve curves[2];
	int active = 0;

	const Curve& current () const { return curves[active]; }
	bool operator== (const CurveSet& o) const
	{
		return active == o.active && curves[0] == o.curves[0] && curves[1] == o.curves[1];
	}
	bool operator!= (const CurveSet& o) const { return !(*this == o); }
};

// 状態ストリームへの読み書き
//  点数 int32 + (hz, db) の double の組
//  + (状態の版 5 以降)バンド数 int32 + (int32 type, double hz, db, q, int32 slope) の組
void writeCurve (Steinberg::IBStreamer& stream, const Curve& curve);
bool readCurve (Steinberg::IBStreamer& stream, Curve& curve, int stateVersion);

} // namespace BendEQ
