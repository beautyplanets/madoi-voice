// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
//
// 方式: 短い窓の正規化相互相関と動的計画法(細かい値は YIN)で音程を測り、WORLD(CheapTrick / D4C / 実時間合成)で声を分析合成して、高さとフォルマントを別々に動かす
// 参照元: D. Talkin, "A Robust Algorithm for Pitch Tracking (RAPT)", in Speech Coding and Synthesis, Elsevier, pp. 495-518, 1995 / A. de Cheveigné, H. Kawahara, "YIN, a fundamental frequency estimator for speech and music", J. Acoust. Soc. Am. 111(4), 1917-1930, 2002 / M. Morise, F. Yokomori, K. Ozawa, "WORLD: A Vocoder-Based High-Quality Speech Synthesis System for Real-Time Applications", IEICE Trans. Inf. & Syst. E99-D(7), 1877-1884, 2016 / 同梱ソースの取得元は external\world\UPSTREAM.txt
#pragma once

// ボイスチェンジャーの音声処理の中核(VST3 にも Windows にも依存しない)。
// WORLD による分析合成と女声化を、決まった先読みで実時間に動かす。

#include "rtpool.h"

#include "world/cheaptrick.h"
#include "world/d4c.h"
#include "world/fft.h"
#include "world/synthesisrealtime.h"

#include <cstdint>
#include <vector>

namespace VoiceChanger {

struct EngineParams
{
	double pitchSt = 16.0;      // ピッチ(半音)
	double formant = 1.10;      // フォルマント倍率
	double lowCompress = 0.5;   // 低い区間(きしみ声)の圧縮の指数(1 = 圧縮しない、0 = 中央値にそろえる)
	double h1Db = 3.0;          // 変換後の H1 を上げる量
	double h2Db = -4.0;         // 変換後の H2 を下げる量
	double lowShelfDb = -3.0;   // 400Hz 以下
	double highShelfDb = -4.0;  // 3kHz 以上
	double breathDb = -30.0;    // 息成分(breathHz より上の非周期成分を足す)
	double breathHz = 2000.0;   // 息を足し始める周波数
	double jitterPct = 0.0;     // 高さの揺れ(フレームごとの F0 の標準偏差、%)
	double shimmerDb = 0.0;     // 大きさの揺れ(フレームごとの音量の標準偏差、dB)
	double hpfRatio = 0.7;      // F0 追従ハイパスのカットオフ = 変換後の F0 × この値
	double mix = 1.0;           // 変換後の音の割合(0〜1)
	bool bypass = false;
};

// 画面表示用: 確定した 1 フレーム分の情報
struct FrameInfo
{
	double inF0 = 0.0;   // 入力の F0(有声区間の延長後。無声は 0)
	double outF0 = 0.0;  // 変換後の F0
};

class VoiceEngine
{
public:
	// 解析の定数(voicelab と同じ値)
	static constexpr double kHopSec = 0.005;
	static constexpr double kF0Min = 35.0, kF0Max = 1000.0;
	static constexpr int kOutlierBack = 20;            // 飛び値の補正: 前 100ms と、先の kTrackLag フレームの中央値から
	static constexpr double kOutlierOct = 0.5;         //   これ(オクターブ)以上離れたら中央値にする
	static constexpr int kOutlierGap = 2;              //   途切れがこのフレーム数以内なら、同じ有声区間とみなす
	static constexpr double kYinClear = 0.15;          // YIN の谷がこれより深ければ、周期がはっきりしている
	static constexpr double kYinAgree = 0.02;          // そのとき追跡の値との差がこの割合以内なら、細かい値は YIN のものを使う
	// 高さの追跡(短い窓の正規化相互相関の山を候補にして、前後のつながりで選ぶ)
	static constexpr int kTrackCand = 9;               // 1 フレームの候補の数(0 番は無声)
	static constexpr int kTrackLag = 11;               // 選ぶのに見る先のフレーム数(55ms)
	static constexpr double kTrackRate = 12000.0;      // 相関を計算するサンプルレートの目安
	static constexpr double kTrackWinSec = 0.018;      // 相関の窓の最短。長い周期では周期 × kTrackWinPeriods
	static constexpr double kTrackWinPeriods = 1.2;
	static constexpr double kTrackMinCorr = 0.25;      // 候補にする山の高さの下限
	static constexpr double kTrackOctCost = 0.06;      // 周期が 1 オクターブ長いごとの不利(倍の周期を避ける)
	static constexpr double kTrackRefRatio = 0.7;      // 声の基準 × この値より低い候補は不利にする
	static constexpr double kTrackRefCost = 0.25;      //   その 1 オクターブごとの不利
	static constexpr double kTrackHighRatio = 2.0;     // 声の基準 × この値より高い候補も不利にする(声道の響きを拾わない)
	static constexpr double kTrackMoveCost = 2.0;      // 隣のフレームから 1 オクターブ動く不利
	static constexpr double kTrackMoveMax = 0.6;       //   動く量の上限(オクターブ)
	static constexpr double kTrackSwitchCost = 0.35;   // 有声 / 無声の切り替えの不利
	static constexpr double kTrackUnvoicedLoud = 0.62; // 無声を選ぶ不利(低域主体の音が鳴っているとき)
	static constexpr double kTrackUnvoiced = 0.30;     //   それ以外
	static constexpr double kTrackSilence = 1e-4;       // これより小さい音は鳴っていないとみなす
	static constexpr double kEnergyRef = 0.1;          // 音量が過去 3 秒の RMS × この値より小さければ無声(背景のハム音などを声にしない)
	static constexpr double kPopHz = 50.0;             // 息の吹かれ(ポップ音)を除いてから測る
	static constexpr int kOnsetExtend = 8;             // 有声区間の頭を前に延ばす最大(40ms)
	static constexpr int kOffsetExtend = 6;            // 終わりを後ろに延ばす最大(30ms)
	static constexpr double kExtendEnergy = 0.15, kExtendLowRatio = 0.6;
	static constexpr int kPulseReachMax = 4;           // 低い声でパルスのあいだを音の切れ目と間違えないよう、前後に見る最大(20ms)
	static constexpr int kHeadFrames = 8;              // 延ばした部分の F0 = 頭(終わり)8 フレームの中央値
	static constexpr int kBridgeSearch = 16;           // 有声区間のあいだの切れ目をつなぐ最大(80ms)
	static constexpr int kBridgeRamp = 10;             // そのうち高さをなめらかに結ぶ範囲(終わりの 50ms)
	static constexpr int kRatioSmooth = 5;             // ピッチ比をならす(25ms)
	static constexpr int kOutSmooth = 8;               // 出力 F0 をならす(40ms)
	static constexpr int kHpfHold = 10;                // HPF: 声の終わりから 50ms 保つ
	static constexpr int kHpfAhead = 10;               //      声の 50ms 前から上げる
	static constexpr int kMedianHistory = 600;         // 基準 F0 = 過去 3 秒の中央値
	static constexpr double kHpfUnvoicedHz = 150.0;
	static constexpr double kLowShelfHz = 400.0, kHighShelfHz = 3000.0;

	// 先読み: 確定させるフレームは、最新の解析フレームよりこれだけ前
	static constexpr int kExtSettle = kTrackLag + 2 * kHeadFrames;  // 有声区間の延長まで確定
	static constexpr int kDelayFrames = kExtSettle + (kRatioSmooth / 2) + (kOutSmooth / 2 - 1) + kHpfAhead;

	VoiceEngine ();
	~VoiceEngine ();
	VoiceEngine (const VoiceEngine&) = delete;
	VoiceEngine& operator= (const VoiceEngine&) = delete;

	void prepare (double sampleRate);
	void reset ();
	void setParams (const EngineParams& p) { p_ = p; }

	// モノラル 1 ブロック。out は in と同じでもよい。
	// 出力は wet / dry を mix で混ぜたもの(どちらも latencySamples() だけ遅れる)
	void process (const float* in, float* out, int n);

	int latencySamples () const { return latency_; }
	static int latencySamplesFor (double sampleRate);

	// 直近に確定したフレーム(画面用、音声スレッドから読む)
	const FrameInfo& lastFrame () const { return last_; }
	int underruns () const { return underruns_; }

private:
	struct Geometry
	{
		int fs = 48000, hop = 240, tmin = 48, tmax = 1373, win = 2746;
		int worldHalf = 4096;  // CheapTrick / D4C に渡す前後の長さ
		int fftWorld = 2048;   // WORLD のスペクトルの FFT 長
		int yinFft = 8192;
		int latency = 0;
	};
	static Geometry geometryFor (double sampleRate);

	void destroy ();
	void pushInput (double x);
	void analyzeNewest (int64_t k);
	void trackCandidates (int64_t k);
	void finalizeTrack (int64_t k);
	void finalizeExtension (int64_t i);
	void bridgeGap (int64_t i);
	double referenceF0 (int64_t newest);
	void finalizeFrame (int64_t j);
	void synthesizeFrame (int64_t j, double f0In, double f0Out, double hpfF0);

	double inAt (int64_t s) const;     // 入力(負の位置は 0)
	double popAt (int64_t s) const;    // kPopHz より下を除いた入力
	double lowAt (int64_t s) const;    // さらに 1kHz ローパスを通したもの
	int fr (int64_t i) const { return static_cast<int> (i & (kFrames - 1)); }

	static constexpr int kFrames = 1024;  // フレームの履歴(5.1 秒)
	static constexpr int kSynthSlots = 256;
	static constexpr size_t kPoolBytesPerBin = 2048; // WORLD 用の置き場の大きさ(FFT 長 1 点あたり)

	Geometry g_;
	EngineParams p_;
	FrameInfo last_;
	int latency_ = 0;
	int underruns_ = 0;

	// 入力の履歴
	std::vector<double> in_, pop_, low_;
	int64_t inMask_ = 0;
	int64_t nIn_ = 0;           // これまでの入力サンプル数
	double hp_[2] {};           // kPopHz ハイパス(2 次)の状態
	double hpB_[3] {}, hpA_[2] {};
	double lp_[4][2] {};        // 1kHz ローパス(2 次 × 4 段)の状態
	double lpB_[4][3] {}, lpA_[4][2] {};

	// フレームごとの値
	int64_t nextFrame_ = 0;     // 次に解析するフレーム
	double aper_[kFrames] {}, naive_[kFrames] {}; // YIN の谷の深さと高さ
	double eF_[kFrames] {}, lrF_[kFrames] {}, pow_[kFrames] {};
	double powSum_ = 0.0;       // 過去 kMedianHistory フレームの pow_ の合計
	bool audible_ = false;      // 最新のフレームが kEnergyRef より大きいか
	double f0Fix_[kFrames] {}, f0Ext_[kFrames] {}, foFinal_[kFrames] {};
	std::vector<double> medScratch_;
	bool forwardFilled (int64_t i, double* tail) const;
	static int pulseReach (double f0);
	bool soundsVoiced (int64_t i, int reach, double peak) const;

	// 高さの追跡
	int trackStep_ = 4;         // 相関は、このサンプル数おきに間引いて計算する
	int trackMin_ = 12, trackMax_ = 345; // 周期の範囲(間引いた後のサンプル数)
	std::vector<double> trackX_, trackSum_, trackPow_, trackCorr_;
	double trackCost_[kFrames][kTrackCand] {};   // そこまでの不利の合計(候補が無ければ kTrackNone)
	double trackLogF0_[kFrames][kTrackCand] {};
	int8_t trackBack_[kFrames][kTrackCand] {};   // 直前のフレームのどの候補から来たか
	static constexpr double kTrackNone = 1e9;
	double trackRaw_[kFrames] {};                // 選ばれた高さ(log2 Hz、飛び値の補正の前)

	// YIN 用の FFT
	std::vector<double> yinX_, yinR_, yinCorr_, yinCmnd_;
	std::vector<double> yinCs_;
	fft_complex* yinXF_ = nullptr;
	fft_complex* yinRF_ = nullptr;
	fft_plan yinPlanX_ {}, yinPlanR_ {}, yinPlanInv_ {};
	bool yinPlans_ = false;

	// WORLD
	CheapTrickOption ctOpt_ {};
	double ctFloor_ = 71.0;      // CheapTrick が有声として扱う F0 の下限
	D4COption d4cOpt_ {};
	RtPool pool_; // 音声処理中に WORLD が使うメモリ
	WorldSynthesizer synth_ {};
	bool synthInit_ = false;
	std::vector<double> local_;
	std::vector<double> spTmp_, apTmp_;
	std::vector<std::vector<double>> spSlot_, apSlot_;
	std::vector<double*> spRow_, apRow_;
	double f0Slot_[kSynthSlots] {};
	int64_t framesAdded_ = 0;
	int64_t synthWritten_ = 0;  // 合成した総サンプル数

	// 出力の FIFO(合成結果と、同じだけ遅らせた原音)
	std::vector<double> wet_, dry_;
	int64_t outMask_ = 0;
	int64_t outRead_ = 0;       // 出力したサンプル数
	double mixCur_ = 1.0;
	uint32_t rng_ = 0x12345678u;
	double gauss ();             // 標準正規乱数(揺れ用、毎回同じ並び)
};

} // namespace VoiceChanger
