// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "processor.h"
#include "filterdesign.h"
#include "plugids.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstmessage.h"

#include <windows.h>
#include <chrono>
#include <cmath>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace BendEQ {

Processor::Processor ()
{
	setControllerClass (kControllerUID);
}

Processor::~Processor ()
{
	stopWorker ();
	delete pending_.exchange (nullptr);
	delete retired_.exchange (nullptr);
}

tresult PLUGIN_API Processor::initialize (FUnknown* context)
{
	tresult result = ProcessorBase::initialize (context); // 入出力バスと共有オブジェクト
	if (result != kResultOk)
		return result;
	startWorker ();
	return kResultOk;
}

tresult PLUGIN_API Processor::terminate ()
{
	stopWorker ();
	delete pending_.exchange (nullptr);
	delete retired_.exchange (nullptr);
	return ProcessorBase::terminate ();
}

// Controller から編集後のカーブが届く(UI スレッド)
tresult PLUGIN_API Processor::notify (IMessage* message)
{
	if (message && message->getMessageID () &&
	    std::strcmp (message->getMessageID (), kMsgCurve) == 0)
	{
		IAttributeList* attrs = message->getAttributes ();
		if (!attrs)
			return kResultOk;
		auto readBin = [attrs] (const char* id, Curve& c) {
			const void* data = nullptr;
			uint32 size = 0;
			return attrs->getBinary (id, data, size) == kResultTrue && data &&
			       size % sizeof (double) == 0 &&
			       c.deserialize (static_cast<const double*> (data), size / sizeof (double));
		};
		CurveSet cs;
		int64 active = 0;
		if (readBin (kAttrCurveA, cs.curves[0]) && readBin (kAttrCurveB, cs.curves[1]) &&
		    attrs->getInt (kAttrActive, active) == kResultTrue)
		{
			cs.active = active ? 1 : 0;
			setCurves (cs);
		}
		return kResultOk;
	}
	return ProcessorBase::notify (message);
}

void Processor::setCurves (const CurveSet& cs)
{
	bool changed;
	{
		std::lock_guard<std::mutex> lock (curveMutex_);
		changed = cs.current () != curves_.current ();
		curves_ = cs;
	}
	if (changed)
		requestDesign (); // 音にかかるカーブが変わったときだけ作り直す
}

//------------------------------------------------------------------------------
// フィルタ設計スレッド
//------------------------------------------------------------------------------
void Processor::startWorker ()
{
	if (worker_.joinable ())
		return;
	{
		std::lock_guard<std::mutex> lock (workMutex_);
		stopWorker_ = false;
	}
	worker_ = std::thread ([this] { workerLoop (); });
}

void Processor::stopWorker ()
{
	if (!worker_.joinable ())
		return;
	{
		std::lock_guard<std::mutex> lock (workMutex_);
		stopWorker_ = true;
	}
	workCv_.notify_all ();
	worker_.join ();
}

void Processor::requestDesign ()
{
	{
		std::lock_guard<std::mutex> lock (workMutex_);
		designRequested_ = true;
	}
	workCv_.notify_one ();
}

FilterKernel* Processor::designKernel (double sampleRate)
{
	Curve c;
	{
		std::lock_guard<std::mutex> lock (curveMutex_);
		c = curves_.current ();
	}
	const std::vector<float> taps = designMinimumPhase (c, sampleRate, tapsForSampleRate (sampleRate));
	return FilterKernel::create (taps, sampleRate);
}

// 設計要求をまとめて処理する(ドラッグ中に何度要求が来ても、最新のカーブで 1 回だけ作る)。
// 音声スレッドが使い終わったフィルタの破棄もここで行う。
void Processor::workerLoop ()
{
	std::unique_lock<std::mutex> lock (workMutex_);
	while (!stopWorker_)
	{
		workCv_.wait_for (lock, std::chrono::milliseconds (10),
		                  [this] { return stopWorker_ || designRequested_; });

		delete retired_.exchange (nullptr, std::memory_order_acq_rel);

		if (stopWorker_)
			break;
		if (!designRequested_ || designSampleRate_ <= 0.0)
			continue;

		designRequested_ = false;
		const double sr = designSampleRate_;
		lock.unlock ();
		FilterKernel* k = designKernel (sr);
		lock.lock ();

		if (sr != designSampleRate_)
		{
			delete k; // 設計中にサンプルレートが変わった
			continue;
		}
		delete pending_.exchange (k, std::memory_order_acq_rel); // 未使用の古いものは捨てる
	}
}

//------------------------------------------------------------------------------
// 処理の準備
//------------------------------------------------------------------------------
// 音声が止まっている間に呼ばれる。フィルタはここで同期的に作り直す。
tresult PLUGIN_API Processor::setupProcessing (ProcessSetup& setup)
{
	const double sr = setup.sampleRate;
	if (sr > 0.0)
	{
		{
			std::lock_guard<std::mutex> lock (workMutex_);
			designSampleRate_ = sr;
			designRequested_ = false;
		}
		delete pending_.exchange (nullptr);
		delete retired_.exchange (nullptr);

		const int partitions = tapsForSampleRate (sr) / Convolver::kBlock;
		if (!conv_.isPrepared () || conv_.sampleRate () != sr || conv_.maxPartitions () != partitions)
			conv_.prepare (sr, partitions);
		conv_.setKernelImmediate (designKernel (sr));
	}
	return ProcessorBase::setupProcessing (setup);
}

tresult PLUGIN_API Processor::setActive (TBool state)
{
	if (state && conv_.isPrepared ())
		conv_.reset ();
	return ProcessorBase::setActive (state);
}

uint32 PLUGIN_API Processor::getLatencySamples ()
{
	return static_cast<uint32> (Convolver::kBlock);
}

void Processor::readParameterChanges (IParameterChanges* changes)
{
	if (!changes)
		return;
	const int32 count = changes->getParameterCount ();
	for (int32 i = 0; i < count; ++i)
	{
		IParamValueQueue* queue = changes->getParameterData (i);
		if (!queue)
			continue;
		const int32 points = queue->getPointCount ();
		if (points <= 0)
			continue;
		int32 offset = 0;
		ParamValue value = 0.0;
		if (queue->getPoint (points - 1, offset, value) != kResultTrue)
			continue;
		switch (queue->getParameterId ())
		{
			case kParamBypass: bypass_.store (value >= 0.5); break;
			case kParamOutputGain: setOutputGainDb (normalizedToGainDb (value)); break;
			default: break;
		}
	}
}

template <typename T>
void Processor::processBlock (T** in, T** out, int32 numIn, int32 numOut, int32 numSamples,
                              uint64 inSilence)
{
	// EQ 前の表示用(処理より先に。in と out が同じバッファのこともある)
	pushInput (in, numIn, numSamples, inSilence);

	const int32 n = (numIn < numOut) ? numIn : numOut;
	if (conv_.isPrepared ())
	{
		conv_.process (in, out, n, numSamples, bypass_.load (std::memory_order_relaxed));
	}
	else
	{
		for (int32 c = 0; c < n; ++c)
			if (in[c] != out[c])
				std::memcpy (out[c], in[c], sizeof (T) * static_cast<size_t> (numSamples));
	}
	for (int32 c = n; c < numOut; ++c)
		std::memset (out[c], 0, sizeof (T) * static_cast<size_t> (numSamples));

	// 出力ゲインと、EQ 後の表示・メーター
	finishOutput (out, numOut, numSamples);
}

tresult PLUGIN_API Processor::process (ProcessData& data)
{
	readParameterChanges (data.inputParameterChanges);

	// 新しいフィルタを受け取る(クロスフェード中・破棄待ちがあるときは次の回に回す)
	if (conv_.isPrepared () && conv_.canAcceptKernel () &&
	    retired_.load (std::memory_order_acquire) == nullptr)
	{
		if (FilterKernel* k = pending_.exchange (nullptr, std::memory_order_acq_rel))
		{
			if (k->sampleRate != conv_.sampleRate () || !conv_.startCrossfade (k))
				retired_.store (k, std::memory_order_release);
		}
	}

	if (data.numSamples > 0 && data.numInputs > 0 && data.numOutputs > 0)
	{
		AudioBusBuffers& inBus = data.inputs[0];
		AudioBusBuffers& outBus = data.outputs[0];
		if (inBus.numChannels > 0 && outBus.numChannels > 0)
		{
			if (data.symbolicSampleSize == kSample32)
			{
				processBlock<Sample32> (inBus.channelBuffers32, outBus.channelBuffers32,
				                        inBus.numChannels, outBus.numChannels, data.numSamples,
				                        inBus.silenceFlags);
			}
			else if (data.symbolicSampleSize == kSample64)
			{
				processBlock<Sample64> (inBus.channelBuffers64, outBus.channelBuffers64,
				                        inBus.numChannels, outBus.numChannels, data.numSamples,
				                        inBus.silenceFlags);
			}
			outBus.silenceFlags = 0; // フィルタの残響があるので無音扱いにしない
		}
	}

	// クロスフェードが終わったフィルタを、設計スレッドに破棄してもらう
	if (retired_.load (std::memory_order_acquire) == nullptr)
	{
		if (FilterKernel* r = conv_.takeRetired ())
			retired_.store (r, std::memory_order_release);
	}
	return kResultOk;
}

//------------------------------------------------------------------------------
// 状態の保存・読み込み
//------------------------------------------------------------------------------
tresult PLUGIN_API Processor::setState (IBStream* state)
{
	if (!state)
		return kResultFalse;
	IBStreamer streamer (state, kLittleEndian);
	int32 version = 0;
	if (!streamer.readInt32 (version))
		return kResultFalse;
	int8 bypass = 0;
	if (streamer.readInt8 (bypass))
		bypass_.store (bypass != 0);
	CurveSet cs;
	if (version >= 2)
		readCurve (streamer, cs.curves[0], version);
	double gainDb = 0.0;
	if (version >= 3)
		streamer.readDouble (gainDb);
	setOutputGainDb (normalizedToGainDb (gainDbToNormalized (gainDb)));
	int8 active = 0;
	if (version >= 4 && streamer.readInt8 (active) && readCurve (streamer, cs.curves[1], version))
		cs.active = active ? 1 : 0;
	else
		cs.curves[1] = cs.curves[0]; // 古い版: B は A と同じにしておく
	setCurves (cs);
	readUiTail (streamer);
	return kResultOk;
}

tresult PLUGIN_API Processor::getState (IBStream* state)
{
	if (!state)
		return kResultFalse;
	IBStreamer streamer (state, kLittleEndian);
	streamer.writeInt32 (kStateVersion);
	streamer.writeInt8 (bypass_.load () ? 1 : 0);
	CurveSet cs;
	{
		std::lock_guard<std::mutex> lock (curveMutex_);
		cs = curves_;
	}
	writeCurve (streamer, cs.curves[0]);
	streamer.writeDouble (outputGainDb ());
	streamer.writeInt8 (static_cast<int8> (cs.active));
	writeCurve (streamer, cs.curves[1]);
	writeUiTail (streamer); // 画面側の状態(プリセット名)を末尾に
	return kResultOk;
}

} // namespace BendEQ
