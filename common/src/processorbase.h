// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "base/source/fstreamer.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "sharedstate.h"
#include "util.h"

#include <atomic>
#include <cmath>
#include <cstring>
#include <string>

namespace Madoi {

//------------------------------------------------------------------------------
// 全プラグイン共通の音声処理部の土台
//  - 入出力は 1 本ずつ、モノラル or ステレオ(同じ構成)
//  - 32bit / 64bit 浮動小数点
//  - 表示用の共有オブジェクト(SharedState)を作り、接続時に Controller へポインタを渡す
//    (Processor と Controller が同じプロセスにいる前提。ファクトリで kDistributable を付けないこと)
//  - 出力ゲイン(約 10ms で追従)と、出力ピークの計測
//------------------------------------------------------------------------------
// 状態の末尾から画面側の状態のバイト列を読む(印が無ければ false。Controller の setComponentState でも使う)
bool readUiTailBytes (Steinberg::IBStreamer& s, std::string& out);

class ProcessorBase : public Steinberg::Vst::AudioEffect
{
public:
	ProcessorBase ();
	~ProcessorBase () override;

	Steinberg::tresult PLUGIN_API initialize (Steinberg::FUnknown* context) override;
	Steinberg::tresult PLUGIN_API terminate () override;
	Steinberg::tresult PLUGIN_API connect (Steinberg::Vst::IConnectionPoint* other) override;
	Steinberg::tresult PLUGIN_API setBusArrangements (Steinberg::Vst::SpeakerArrangement* inputs,
	                                                  Steinberg::int32 numIns,
	                                                  Steinberg::Vst::SpeakerArrangement* outputs,
	                                                  Steinberg::int32 numOuts) override;
	Steinberg::tresult PLUGIN_API canProcessSampleSize (Steinberg::int32 symbolicSampleSize) override;
	Steinberg::tresult PLUGIN_API setupProcessing (Steinberg::Vst::ProcessSetup& setup) override;
	Steinberg::tresult PLUGIN_API setActive (Steinberg::TBool state) override;

protected:
	SharedState* shared () const { return shared_; }
	double sampleRate () const { return processSetup.sampleRate > 0 ? processSetup.sampleRate : 48000.0; }

	// 画面側の状態(プリセット名など)を、自分の状態の末尾に書く / 読む。
	// getState の最後に writeUiTail、setState の最後に readUiTail を呼ぶ。
	// 末尾に足すだけなので、古い版のプラグインが新しい状態を読んでも、知らない部分は読まれない
	// (パラメータを増やすときは、版数で読む個数を決めること。末尾を誤ってパラメータとして読まないように)
	void writeUiTail (Steinberg::IBStreamer& s);
	void readUiTail (Steinberg::IBStreamer& s);

	// 出力ゲイン(dB)。パラメータ変更や状態の読み込みから呼ぶ
	void setOutputGainDb (double db) { gainDb_.store (db); }
	double outputGainDb () const { return gainDb_.load (); }

	// 処理前の波形を表示用に流す(処理より先に呼ぶ。in と out が同じバッファのこともある)
	template <typename T>
	void pushInput (T** in, Steinberg::int32 numIn, Steinberg::int32 numSamples, Steinberg::uint64 silence);

	// 出力ゲインをかけ、処理後の波形とピークを表示用に流す(処理の最後に呼ぶ)
	template <typename T>
	void finishOutput (T** out, Steinberg::int32 numOut, Steinberg::int32 numSamples);

private:
	void sendSharedState ();

	SharedState* shared_ = nullptr;
	std::atomic<double> gainDb_ {0.0};
	double gainCur_ = 1.0; // 音声スレッド: 滑らかに追従する現在のゲイン(倍率)
};

template <typename T>
void ProcessorBase::pushInput (T** in, Steinberg::int32 numIn, Steinberg::int32 numSamples,
                               Steinberg::uint64 silence)
{
	if (!shared_ || !in || numIn <= 0)
		return;
	const T* l = (silence & 1) ? nullptr : in[0];
	const T* r = numIn > 1 ? ((silence & 2) ? nullptr : in[1]) : l;
	shared_->input.push (l, r, numSamples);
}

template <typename T>
void ProcessorBase::finishOutput (T** out, Steinberg::int32 numOut, Steinberg::int32 numSamples)
{
	if (!out || numOut <= 0)
		return;
	const double target = std::pow (10.0, gainDb_.load (std::memory_order_relaxed) / 20.0);
	const double coef = 1.0 - std::exp (-1.0 / (0.01 * sampleRate ()));
	double g = gainCur_;
	float peak[2] = {0.0f, 0.0f};
	const Steinberg::int32 meterCh = numOut < 2 ? numOut : 2;
	for (Steinberg::int32 i = 0; i < numSamples; ++i)
	{
		g += (target - g) * coef;
		for (Steinberg::int32 c = 0; c < numOut; ++c)
		{
			const T v = static_cast<T> (out[c][i] * g);
			out[c][i] = v;
			if (c < meterCh)
			{
				const float a = static_cast<float> (v < 0 ? -v : v);
				if (a > peak[c])
					peak[c] = a;
			}
		}
	}
	if (std::fabs (g - target) < 1e-7)
		g = target;
	gainCur_ = g;

	if (shared_)
	{
		shared_->output.push (out[0], numOut > 1 ? out[1] : out[0], numSamples);
		shared_->peak[0].update (peak[0]);
		shared_->peak[1].update (numOut > 1 ? peak[1] : peak[0]);
	}
}

} // namespace Madoi
