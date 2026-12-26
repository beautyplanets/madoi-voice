// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "convolver.h"
#include "curve.h"
#include "processorbase.h"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace BendEQ {

using namespace Madoi;

//------------------------------------------------------------------------------
// 音声処理部
//  - 入力をスペクトル表示用に GUI へ流す(EQ 前)
//  - カーブから作った最小位相 FIR を、分割畳み込みでかける(遅延 Convolver::kBlock サンプル)
//  - フィルタの設計は専用のスレッドで行い、できたものをロックなしで音声スレッドへ渡す
//------------------------------------------------------------------------------
class Processor : public Madoi::ProcessorBase
{
public:
	Processor ();
	~Processor () override;

	static Steinberg::FUnknown* createInstance (void*)
	{
		return static_cast<Steinberg::Vst::IAudioProcessor*> (new Processor ());
	}

	Steinberg::tresult PLUGIN_API initialize (Steinberg::FUnknown* context) override;
	Steinberg::tresult PLUGIN_API terminate () override;
	Steinberg::tresult PLUGIN_API notify (Steinberg::Vst::IMessage* message) override;

	Steinberg::tresult PLUGIN_API setupProcessing (Steinberg::Vst::ProcessSetup& setup) override;
	Steinberg::tresult PLUGIN_API setActive (Steinberg::TBool state) override;
	Steinberg::uint32 PLUGIN_API getLatencySamples () override;
	Steinberg::tresult PLUGIN_API process (Steinberg::Vst::ProcessData& data) override;

	Steinberg::tresult PLUGIN_API setState (Steinberg::IBStream* state) override;
	Steinberg::tresult PLUGIN_API getState (Steinberg::IBStream* state) override;

private:
	void readParameterChanges (Steinberg::Vst::IParameterChanges* changes);
	void setCurves (const CurveSet& cs);

	template <typename T>
	void processBlock (T** in, T** out, Steinberg::int32 numIn, Steinberg::int32 numOut,
	                   Steinberg::int32 numSamples, Steinberg::uint64 inSilence);

	// フィルタ設計スレッド
	void startWorker ();
	void stopWorker ();
	void workerLoop ();
	void requestDesign ();
	FilterKernel* designKernel (double sampleRate);

	std::atomic<bool> bypass_ {false};

	// カーブ A/B(UI スレッドと設計スレッドが使う。音声スレッドは触らない)。音にかかるのは使用中の側
	std::mutex curveMutex_;
	CurveSet curves_;

	// 畳み込み(音声スレッド)
	Convolver conv_;

	// 設計スレッド → 音声スレッド: できたフィルタ
	std::atomic<FilterKernel*> pending_ {nullptr};
	// 音声スレッド → 設計スレッド: 使い終わったフィルタ(破棄してもらう)
	std::atomic<FilterKernel*> retired_ {nullptr};

	std::thread worker_;
	std::mutex workMutex_;
	std::condition_variable workCv_;
	bool stopWorker_ = false;
	bool designRequested_ = false;
	double designSampleRate_ = 0.0;
};

} // namespace BendEQ
