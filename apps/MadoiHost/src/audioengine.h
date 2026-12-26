// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
// MadoiHost: WASAPI(共有モード)での入出力。入力はマイク / WAV のループ / 無音
#pragma once

#include <windows.h>
#include <atomic>
#include <functional>
#include <string>
#include <thread>
#include <vector>

struct IMMDevice;
struct IAudioClient;
struct IAudioRenderClient;
struct IAudioCaptureClient;

namespace MadoiHost {

enum class InputMode : int
{
	Silence = 0,
	Mic = 1,
	Wav = 2,
};

// ステレオ float の音声データ(WAV を読み込んだもの)
struct StereoClip
{
	std::vector<float> l, r;
	double sampleRate = 0;
	size_t size () const { return l.size (); }
};

// WAV を読んで、指定のサンプルレートに変換する(線形補間)。失敗したら err に理由
bool loadWav (const std::wstring& path, double targetRate, StereoClip& out, std::wstring& err);

class AudioEngine
{
public:
	// in[2], out[2], numSamples(<= maxBlock)
	using Callback = std::function<void (float* const*, float* const*, int)>;

	~AudioEngine () { stop (); }

	// 出力デバイスを開いてサンプルレートなどを決める(start の前に一度)
	bool open (std::wstring& err);
	void close ();
	bool isOpen () const { return client_ != nullptr; }
	double sampleRate () const { return sampleRate_; }
	int maxBlock () const { return static_cast<int> (bufferFrames_); }

	// mode == Mic のときは録音デバイスも開く。clip は Wav のとき使う(呼び出し側が保持)
	bool start (InputMode mode, const StereoClip* clip, Callback cb, std::wstring& err);
	void stop ();
	bool running () const { return running_; }

	std::atomic<bool> muteOutput {false};
	float cpuLoad () const { return cpuLoad_.load (); } // 0..1(処理時間 / 実時間)
	float inputPeak () { return inPeak_.exchange (0.0f); }
	float outputPeak () { return outPeak_.exchange (0.0f); }

private:
	void run ();
	void pullCapture ();
	void fillInput (float* l, float* r, int n);

	IMMDevice* device_ = nullptr;
	IAudioClient* client_ = nullptr;
	IAudioRenderClient* render_ = nullptr;
	IAudioClient* capClient_ = nullptr;
	IAudioCaptureClient* capture_ = nullptr;
	HANDLE event_ = nullptr;
	double sampleRate_ = 48000.0;
	unsigned bufferFrames_ = 0;

	InputMode mode_ = InputMode::Silence;
	const StereoClip* clip_ = nullptr;
	size_t clipPos_ = 0;
	Callback cb_;

	// マイク入力のためのリングバッファ(音声スレッドの中だけで使う)
	std::vector<float> ringL_, ringR_;
	size_t ringRead_ = 0, ringWrite_ = 0;
	bool ringPrimed_ = false;

	std::thread thread_;
	std::atomic<bool> running_ {false};
	std::atomic<bool> quit_ {false};
	std::atomic<float> cpuLoad_ {0.0f};
	std::atomic<float> inPeak_ {0.0f}, outPeak_ {0.0f};
};

} // namespace MadoiHost
