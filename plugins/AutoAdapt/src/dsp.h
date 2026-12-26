// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: 12 音の強さと低音の強さを、合成した伴奏から求めた 24 キーの型と照合してキーを推定する(keydetect.h)
#pragma once

#include "keydetect.h"
#include "plugids.h"

namespace AutoAdapt {

struct Params
{
	int mode = kModeAuto;
	double analysisSec = kSpecAnalysisTime.def;
	double thresholdPercent = kSpecThreshold.def;
	int manualKey = 0;     // 0 = なし、1〜24
	int reanalyzeToggle = 0;
	bool bypass = false;
};

// 渡すキー(共有メモリへ書く内容)
struct Published
{
	int state = 0; // 0 = 未判定、1 = 自動で適用中、2 = 手動確定
	int tonic = 0;
	int mode = 0;
};

// 画面用
struct Meter
{
	int status = kStatusWaiting;
	bool hasResult = false;
	int tonic = 0, mode = 0;
	double confidence = 0.0;
	double progress = 0.0; // 0〜1
	float levelDb = -200.0f;
};

//------------------------------------------------------------------------------
// 判定の流れ(音は通すだけ)
//  - 音(-55dBFS 以上)が来たら分析を始め、音のある時間が Analysis Time に達したら判定する
//  - Auto: 確信度がしきい値以上なら適用(渡す)。未満なら渡さず、結果と確信度を表示して手動を促す
//  - 未満のときも、音のある時間が 30 秒(kMaxListenSec)になるまで聴き続け、しきい値以上になった時点で適用する。
//    適用したあとも同じ所まで聴き続け、使う音の違うキーが kReviseConfidence 以上になったら直す。平行調の名前は聴き終わりに 1 回だけ直す
//  - Manual: 判定を表示するだけ。確定ボタン(画面)で手動確定のキーとして渡す
//  - 手動確定のキーがあれば、それをいつも優先して渡す(自動判定では上書きしない)
//  - 再判定: その時点から分析し直す。判定が終わるまで、それまで渡していたキーをそのまま渡す。
//    新しい判定の確信度がしきい値以上ならキーを更新する。未満なら前のキーのまま
//  - 曲の切れ目: 3 秒以上の無音(-60dBFS 未満)のあと音が来たら、次の曲として分析し直す。
//    この場合は前の曲の(自動の)キーを捨て、判定が決まるまで未判定を渡す(違う曲のキーで歌い始めないため)
//  - Bypass: 何も渡さない(未判定)
//------------------------------------------------------------------------------
class Engine
{
public:
	void prepare (double sampleRate);
	void reset ();
	void setParams (const Params& p);
	// mono: 左右の平均
	void process (const float* mono, int numSamples, Meter& m);
	Published published () const;
	int status () const { return status_; } // 今の状態(kStatus…)

	static constexpr double kGateDb = -55.0;
	static constexpr double kSilenceDb = -60.0;
	static constexpr double kSongGapSec = 3.0;
	static constexpr double kMaxListenSec = 30.0;
	static constexpr double kReviseConfidence = 0.9;

private:
	void startAnalysis (bool newSong);
	void judge ();

	double sr_ = 48000.0;
	Params p_;
	KeyDetector det_;
	int status_ = kStatusWaiting;
	bool analyzing_ = false;   // Analysis Time に達するまで
	bool listening_ = false;   // 達したあとも聴き続けている間を含む
	double judgedSec_ = 0.0;   // 最後に判定したときの長さ
	bool started_ = false;     // この曲の音が来た
	double silentSec_ = 0.0;
	int lastToggle_ = -1;
	// 判定結果
	bool hasResult_ = false;
	KeyDetector::Result result_;
	// 自動で渡しているキー
	bool autoValid_ = false;
	bool autoFresh_ = false;   // 今の分析で決めたキー(再判定の前のキーではない)
	int autoTonic_ = 0, autoMode_ = 0;
};

} // namespace AutoAdapt
