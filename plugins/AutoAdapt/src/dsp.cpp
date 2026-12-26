// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "dsp.h"

#include <algorithm>
#include <cmath>

namespace AutoAdapt {

void Engine::prepare (double sampleRate)
{
	sr_ = sampleRate > 0 ? sampleRate : 48000.0;
	det_.prepare (sr_);
	reset ();
}

void Engine::reset ()
{
	det_.reset ();
	status_ = kStatusWaiting;
	analyzing_ = listening_ = false;
	judgedSec_ = 0.0;
	started_ = false;
	silentSec_ = 0.0;
	hasResult_ = false;
	autoValid_ = autoFresh_ = false;
}

void Engine::setParams (const Params& p)
{
	if (lastToggle_ >= 0 && p.reanalyzeToggle != lastToggle_)
		startAnalysis (false);
	lastToggle_ = p.reanalyzeToggle;
	p_ = p;
}

void Engine::startAnalysis (bool newSong)
{
	det_.reset ();
	analyzing_ = listening_ = true;
	judgedSec_ = 0.0;
	autoFresh_ = false;
	started_ = true;
	hasResult_ = false;
	if (newSong)
		autoValid_ = false; // 前の曲のキーは使わない
}

// 今まで聴いた分で判定し、適用するかを決める
void Engine::judge ()
{
	const KeyDetector::Result r = det_.result ();
	if (!r.valid)
		return;
	const bool kept = autoFresh_ && KeyDetector::sameScale (r.tonic, r.mode, autoTonic_, autoMode_);
	// 適用したあと、使う音の違うキーに変えるのは、はっきりしたときだけ
	const double need = autoFresh_ ? std::max (p_.thresholdPercent / 100.0, kReviseConfidence) : p_.thresholdPercent / 100.0;
	if (autoFresh_ && !kept && r.confidence < need)
		return; // 画面も適用中のキーのまま
	hasResult_ = true;
	result_ = r;
	if (kept && det_.activeSeconds () < kMaxListenSec)
	{
		// 平行調の間で名前が行き来しないように、聴き終わるまでは確信度だけ更新する
		result_.tonic = autoTonic_;
		result_.mode = autoMode_;
	}
	else if (p_.mode == kModeAuto && (kept || r.confidence >= need))
	{
		autoValid_ = autoFresh_ = true;
		autoTonic_ = r.tonic;
		autoMode_ = r.mode;
	}
}

void Engine::process (const float* mono, int numSamples, Meter& m)
{
	double e = 0.0;
	for (int i = 0; i < numSamples; ++i)
		e += static_cast<double> (mono[i]) * mono[i];
	const double db = numSamples > 0 ? 10.0 * std::log10 (e / numSamples + 1e-20) : -200.0;
	m.levelDb = static_cast<float> (db);
	const double blockSec = numSamples / sr_;

	// 曲の切れ目
	if (db < kSilenceDb)
		silentSec_ += blockSec;
	else
	{
		if (db >= kGateDb && (!started_ || silentSec_ >= kSongGapSec))
			startAnalysis (true);
		silentSec_ = 0.0;
	}

	if (listening_)
	{
		for (int i = 0; i < numSamples; ++i)
			det_.push (mono[i]);
		const double sec = det_.activeSeconds ();
		if (sec >= p_.analysisSec && sec > judgedSec_)
		{
			judgedSec_ = sec;
			analyzing_ = false;
			judge ();
			listening_ = sec < kMaxListenSec;
		}
	}

	// 状態(表示用)
	int t = 0, md = 0;
	if (p_.bypass)
		status_ = kStatusBypass;
	else if (decodeKey (p_.manualKey, t, md))
		status_ = kStatusManual;
	else if (analyzing_)
		status_ = kStatusAnalyzing;
	else if (!hasResult_)
		status_ = kStatusWaiting;
	else if (p_.mode == kModeManual)
		status_ = kStatusShowOnly;
	else if (autoValid_ && autoTonic_ == result_.tonic && autoMode_ == result_.mode)
		status_ = kStatusApplied;
	else
		status_ = kStatusLowConf;

	m.status = status_;
	m.hasResult = hasResult_;
	m.tonic = result_.tonic;
	m.mode = result_.mode;
	m.confidence = hasResult_ ? result_.confidence : 0.0;
	m.progress = analyzing_ ? std::clamp (det_.activeSeconds () / p_.analysisSec, 0.0, 1.0) : (hasResult_ ? 1.0 : 0.0);
}

Published Engine::published () const
{
	Published pb;
	if (p_.bypass)
		return pb;
	int t = 0, md = 0;
	if (decodeKey (p_.manualKey, t, md))
	{
		pb.state = 2;
		pb.tonic = t;
		pb.mode = md;
		return pb;
	}
	// Manual モードでは自動では渡さない
	if (p_.mode == kModeAuto && autoValid_)
	{
		pb.state = 1;
		pb.tonic = autoTonic_;
		pb.mode = autoMode_;
	}
	return pb;
}

} // namespace AutoAdapt
