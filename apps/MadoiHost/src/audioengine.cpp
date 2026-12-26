// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "audioengine.h"
#include "hostlang.h"

#include <audioclient.h>
#include <avrt.h>
#include <mmdeviceapi.h>
#include <mmreg.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace MadoiHost {

namespace {
template <class T>
void safeRelease (T*& p)
{
	if (p)
	{
		p->Release ();
		p = nullptr;
	}
}

std::wstring hrText (const wchar_t* what, HRESULT hr)
{
	wchar_t buf[256];
	swprintf (buf, 256, L"%s (HRESULT 0x%08X)", what, static_cast<unsigned> (hr));
	return buf;
}

// KSDATAFORMAT_SUBTYPE_IEEE_FLOAT(ksuser.lib を使わずに済むよう自前で定義)
const GUID kSubtypeFloat = {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};

WAVEFORMATEXTENSIBLE floatStereo (double rate)
{
	WAVEFORMATEXTENSIBLE f {};
	f.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
	f.Format.nChannels = 2;
	f.Format.nSamplesPerSec = static_cast<DWORD> (rate);
	f.Format.wBitsPerSample = 32;
	f.Format.nBlockAlign = 8;
	f.Format.nAvgBytesPerSec = f.Format.nSamplesPerSec * 8;
	f.Format.cbSize = sizeof (WAVEFORMATEXTENSIBLE) - sizeof (WAVEFORMATEX);
	f.Samples.wValidBitsPerSample = 32;
	f.dwChannelMask = SPEAKER_FRONT_LEFT | SPEAKER_FRONT_RIGHT;
	f.SubFormat = kSubtypeFloat;
	return f;
}

const CLSID kCLSID_MMDeviceEnumerator = __uuidof (MMDeviceEnumerator);
const IID kIID_IMMDeviceEnumerator = __uuidof (IMMDeviceEnumerator);
const IID kIID_IAudioClient = __uuidof (IAudioClient);
const IID kIID_IAudioRenderClient = __uuidof (IAudioRenderClient);
const IID kIID_IAudioCaptureClient = __uuidof (IAudioCaptureClient);

constexpr DWORD kAutoConvert = AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
} // namespace

//------------------------------------------------------------------------
bool loadWav (const std::wstring& path, double targetRate, StereoClip& out, std::wstring& err)
{
	FILE* fp = _wfopen (path.c_str (), L"rb");
	if (!fp)
	{
		err = tr (L"ファイルを開けません:\n", L"Cannot open the file:\n") + path;
		return false;
	}
	std::vector<unsigned char> file;
	fseek (fp, 0, SEEK_END);
	long len = ftell (fp);
	fseek (fp, 0, SEEK_SET);
	if (len > 0)
	{
		file.resize (static_cast<size_t> (len));
		if (fread (file.data (), 1, file.size (), fp) != file.size ()) file.clear ();
	}
	fclose (fp);
	auto u16 = [&] (size_t p) { return static_cast<unsigned> (file[p] | (file[p + 1] << 8)); };
	auto u32 = [&] (size_t p) { return static_cast<unsigned> (u16 (p) | (u16 (p + 2) << 16)); };

	if (file.size () < 12 || memcmp (file.data (), "RIFF", 4) != 0 || memcmp (file.data () + 8, "WAVE", 4) != 0)
	{
		err = tr (L"WAV(RIFF)形式ではありません", L"This is not a WAV (RIFF) file");
		return false;
	}
	unsigned fmtTag = 0, channels = 0, rate = 0, bits = 0;
	size_t dataPos = 0, dataLen = 0;
	for (size_t p = 12; p + 8 <= file.size ();)
	{
		unsigned sz = u32 (p + 4);
		size_t body = p + 8;
		if (memcmp (file.data () + p, "fmt ", 4) == 0 && body + 16 <= file.size ())
		{
			fmtTag = u16 (body);
			channels = u16 (body + 2);
			rate = u32 (body + 4);
			bits = u16 (body + 14);
			if (fmtTag == 0xFFFE && sz >= 40 && body + 26 <= file.size ()) fmtTag = u16 (body + 24); // EXTENSIBLE の SubFormat 先頭
		}
		else if (memcmp (file.data () + p, "data", 4) == 0)
		{
			dataPos = body;
			dataLen = std::min<size_t> (sz, file.size () - body);
		}
		p = body + sz + (sz & 1);
	}
	bool isFloat = fmtTag == 3 && bits == 32;
	bool isPcm = fmtTag == 1 && (bits == 16 || bits == 24 || bits == 32);
	if (!dataPos || channels == 0 || rate == 0 || !(isFloat || isPcm))
	{
		err = tr (L"対応していない WAV です(PCM 16/24/32bit か float 32bit のみ)", L"Unsupported WAV format (only 16/24/32-bit PCM or 32-bit float)");
		return false;
	}
	size_t frameBytes = channels * (bits / 8);
	size_t frames = dataLen / frameBytes;
	if (frames == 0)
	{
		err = tr (L"音声データが空です", L"The file contains no audio data");
		return false;
	}
	auto sample = [&] (size_t frame, unsigned ch) -> float {
		size_t p = dataPos + frame * frameBytes + ch * (bits / 8);
		if (isFloat)
		{
			float f;
			memcpy (&f, &file[p], 4);
			return f;
		}
		if (bits == 16) return static_cast<int16_t> (u16 (p)) / 32768.0f;
		if (bits == 24)
		{
			int v = static_cast<int> (file[p] | (file[p + 1] << 8) | (file[p + 2] << 16));
			if (v & 0x800000) v -= 0x1000000;
			return v / 8388608.0f;
		}
		return static_cast<int32_t> (u32 (p)) / 2147483648.0f;
	};
	std::vector<float> l (frames), r (frames);
	for (size_t i = 0; i < frames; ++i)
	{
		l[i] = sample (i, 0);
		r[i] = channels > 1 ? sample (i, 1) : l[i];
	}
	out.sampleRate = targetRate;
	if (std::fabs (rate - targetRate) < 0.5)
	{
		out.l = std::move (l);
		out.r = std::move (r);
		return true;
	}
	// 線形補間で変換(テスト用なので簡易)
	double step = rate / targetRate;
	size_t n = static_cast<size_t> (frames / step);
	out.l.resize (n);
	out.r.resize (n);
	for (size_t i = 0; i < n; ++i)
	{
		double x = i * step;
		size_t i0 = static_cast<size_t> (x);
		size_t i1 = std::min (i0 + 1, frames - 1);
		float t = static_cast<float> (x - i0);
		out.l[i] = l[i0] + (l[i1] - l[i0]) * t;
		out.r[i] = r[i0] + (r[i1] - r[i0]) * t;
	}
	return true;
}

//------------------------------------------------------------------------
bool AudioEngine::open (std::wstring& err)
{
	close ();
	IMMDeviceEnumerator* en = nullptr;
	HRESULT hr = CoCreateInstance (kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL, kIID_IMMDeviceEnumerator, reinterpret_cast<void**> (&en));
	if (FAILED (hr))
	{
		err = hrText (tr (L"オーディオデバイスの一覧を取得できません", L"Cannot list the audio devices"), hr);
		return false;
	}
	hr = en->GetDefaultAudioEndpoint (eRender, eConsole, &device_);
	en->Release ();
	if (FAILED (hr))
	{
		err = hrText (tr (L"既定の再生デバイスがありません", L"There is no default playback device"), hr);
		return false;
	}
	hr = device_->Activate (kIID_IAudioClient, CLSCTX_ALL, nullptr, reinterpret_cast<void**> (&client_));
	if (FAILED (hr))
	{
		err = hrText (tr (L"再生デバイスを開けません", L"Cannot open the playback device"), hr);
		close ();
		return false;
	}
	WAVEFORMATEX* mix = nullptr;
	client_->GetMixFormat (&mix);
	sampleRate_ = mix ? mix->nSamplesPerSec : 48000.0;
	CoTaskMemFree (mix);

	// 10ms のバッファ、イベント駆動。形式は float ステレオに固定(Windows に変換してもらう)
	WAVEFORMATEXTENSIBLE fmt = floatStereo (sampleRate_);
	hr = client_->Initialize (AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK | kAutoConvert, 100000, 0,
	                          &fmt.Format, nullptr);
	if (FAILED (hr))
	{
		err = hrText (tr (L"再生デバイスの初期化に失敗しました", L"Failed to initialize the playback device"), hr);
		close ();
		return false;
	}
	client_->GetBufferSize (&bufferFrames_);
	event_ = CreateEventW (nullptr, FALSE, FALSE, nullptr);
	client_->SetEventHandle (event_);
	hr = client_->GetService (kIID_IAudioRenderClient, reinterpret_cast<void**> (&render_));
	if (FAILED (hr))
	{
		err = hrText (tr (L"再生デバイスの準備に失敗しました", L"Failed to prepare the playback device"), hr);
		close ();
		return false;
	}
	return true;
}

void AudioEngine::close ()
{
	stop ();
	safeRelease (render_);
	safeRelease (client_);
	safeRelease (device_);
	if (event_)
	{
		CloseHandle (event_);
		event_ = nullptr;
	}
}

bool AudioEngine::start (InputMode mode, const StereoClip* clip, Callback cb, std::wstring& err)
{
	stop ();
	if (!client_)
	{
		err = tr (L"再生デバイスが開かれていません", L"The playback device is not open");
		return false;
	}
	mode_ = mode;
	clip_ = clip;
	clipPos_ = 0;
	cb_ = std::move (cb);
	if (mode_ == InputMode::Wav && (!clip_ || clip_->size () == 0)) mode_ = InputMode::Silence;

	if (mode_ == InputMode::Mic)
	{
		IMMDeviceEnumerator* en = nullptr;
		IMMDevice* dev = nullptr;
		HRESULT hr = CoCreateInstance (kCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL, kIID_IMMDeviceEnumerator, reinterpret_cast<void**> (&en));
		if (SUCCEEDED (hr)) hr = en->GetDefaultAudioEndpoint (eCapture, eConsole, &dev);
		safeRelease (en);
		if (SUCCEEDED (hr)) hr = dev->Activate (kIID_IAudioClient, CLSCTX_ALL, nullptr, reinterpret_cast<void**> (&capClient_));
		safeRelease (dev);
		WAVEFORMATEXTENSIBLE fmt = floatStereo (sampleRate_);
		if (SUCCEEDED (hr)) hr = capClient_->Initialize (AUDCLNT_SHAREMODE_SHARED, kAutoConvert, 1000000, 0, &fmt.Format, nullptr);
		if (SUCCEEDED (hr)) hr = capClient_->GetService (kIID_IAudioCaptureClient, reinterpret_cast<void**> (&capture_));
		if (SUCCEEDED (hr)) hr = capClient_->Start ();
		if (FAILED (hr))
		{
			err = hrText (tr (L"録音デバイス(マイク)を開けません", L"Cannot open the recording device (microphone)"), hr);
			safeRelease (capture_);
			safeRelease (capClient_);
			return false;
		}
		size_t ringSize = static_cast<size_t> (sampleRate_); // 1 秒
		ringL_.assign (ringSize, 0.0f);
		ringR_.assign (ringSize, 0.0f);
		ringRead_ = ringWrite_ = 0;
		ringPrimed_ = false;
	}

	// 始める前に無音で埋めておく
	BYTE* buf = nullptr;
	if (SUCCEEDED (render_->GetBuffer (bufferFrames_, &buf))) render_->ReleaseBuffer (bufferFrames_, AUDCLNT_BUFFERFLAGS_SILENT);

	quit_ = false;
	running_ = true;
	thread_ = std::thread ([this] { run (); });
	HRESULT hr = client_->Start ();
	if (FAILED (hr))
	{
		err = hrText (tr (L"再生を開始できません", L"Cannot start playback"), hr);
		stop ();
		return false;
	}
	return true;
}

void AudioEngine::stop ()
{
	if (thread_.joinable ())
	{
		quit_ = true;
		if (event_) SetEvent (event_);
		thread_.join ();
	}
	if (client_)
	{
		client_->Stop ();
		client_->Reset ();
	}
	if (capClient_) capClient_->Stop ();
	safeRelease (capture_);
	safeRelease (capClient_);
	running_ = false;
}

void AudioEngine::pullCapture ()
{
	if (!capture_) return;
	const size_t size = ringL_.size ();
	UINT32 packet = 0;
	while (SUCCEEDED (capture_->GetNextPacketSize (&packet)) && packet > 0)
	{
		BYTE* data = nullptr;
		UINT32 frames = 0;
		DWORD flags = 0;
		if (FAILED (capture_->GetBuffer (&data, &frames, &flags, nullptr, nullptr))) break;
		const float* f = reinterpret_cast<const float*> (data);
		for (UINT32 i = 0; i < frames; ++i)
		{
			bool silent = (flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0;
			ringL_[ringWrite_ % size] = silent ? 0.0f : f[i * 2];
			ringR_[ringWrite_ % size] = silent ? 0.0f : f[i * 2 + 1];
			++ringWrite_;
		}
		capture_->ReleaseBuffer (frames);
		// 溢れたら古い方を捨てる
		if (ringWrite_ - ringRead_ > size) ringRead_ = ringWrite_ - size;
	}
}

void AudioEngine::fillInput (float* l, float* r, int n)
{
	switch (mode_)
	{
	case InputMode::Mic:
	{
		const size_t size = ringL_.size ();
		size_t fill = ringWrite_ - ringRead_;
		// 溜まりすぎ(クロックのずれ)なら遅れを詰める。足りないときは溜まるまで無音
		const size_t target = bufferFrames_ * 2;
		if (fill > target + bufferFrames_ * 4) ringRead_ = ringWrite_ - target, fill = target;
		if (!ringPrimed_ && fill >= target) ringPrimed_ = true;
		for (int i = 0; i < n; ++i)
		{
			if (ringPrimed_ && ringRead_ < ringWrite_)
			{
				l[i] = ringL_[ringRead_ % size];
				r[i] = ringR_[ringRead_ % size];
				++ringRead_;
			}
			else
			{
				l[i] = r[i] = 0.0f;
				ringPrimed_ = false;
			}
		}
		break;
	}
	case InputMode::Wav:
		for (int i = 0; i < n; ++i)
		{
			l[i] = clip_->l[clipPos_];
			r[i] = clip_->r[clipPos_];
			if (++clipPos_ >= clip_->size ()) clipPos_ = 0;
		}
		break;
	default:
		std::fill (l, l + n, 0.0f);
		std::fill (r, r + n, 0.0f);
		break;
	}
}

void AudioEngine::run ()
{
	DWORD taskIndex = 0;
	HANDLE task = AvSetMmThreadCharacteristicsW (L"Pro Audio", &taskIndex);

	const int maxN = static_cast<int> (bufferFrames_);
	std::vector<float> inL (maxN), inR (maxN), outL (maxN), outR (maxN);
	float* in[2] = {inL.data (), inR.data ()};
	float* out[2] = {outL.data (), outR.data ()};
	LARGE_INTEGER freq, t0, t1;
	QueryPerformanceFrequency (&freq);
	double load = 0.0;

	while (!quit_)
	{
		WaitForSingleObject (event_, 200);
		if (quit_) break;
		pullCapture ();

		UINT32 padding = 0;
		if (FAILED (client_->GetCurrentPadding (&padding))) continue;
		int n = static_cast<int> (bufferFrames_ - padding);
		if (n <= 0) continue;
		BYTE* buf = nullptr;
		if (FAILED (render_->GetBuffer (n, &buf))) continue;
		float* dst = reinterpret_cast<float*> (buf);

		QueryPerformanceCounter (&t0);
		fillInput (inL.data (), inR.data (), n);
		float ip = 0.0f;
		for (int i = 0; i < n; ++i) ip = std::max ({ip, std::fabs (inL[i]), std::fabs (inR[i])});

		if (cb_)
			cb_ (in, out, n);
		else
		{
			std::copy (inL.begin (), inL.begin () + n, outL.begin ());
			std::copy (inR.begin (), inR.begin () + n, outR.begin ());
		}
		QueryPerformanceCounter (&t1);

		float op = 0.0f;
		const bool mute = muteOutput.load ();
		for (int i = 0; i < n; ++i)
		{
			float a = outL[i], b = outR[i];
			if (!std::isfinite (a)) a = 0.0f; // 万一の NaN でスピーカーを壊さないように
			if (!std::isfinite (b)) b = 0.0f;
			op = std::max ({op, std::fabs (a), std::fabs (b)});
			dst[i * 2] = mute ? 0.0f : std::clamp (a, -1.0f, 1.0f);
			dst[i * 2 + 1] = mute ? 0.0f : std::clamp (b, -1.0f, 1.0f);
		}
		render_->ReleaseBuffer (n, 0);

		double used = static_cast<double> (t1.QuadPart - t0.QuadPart) / freq.QuadPart;
		double avail = n / sampleRate_;
		load += (used / avail - load) * 0.05;
		cpuLoad_ = static_cast<float> (load);
		if (ip > inPeak_.load ()) inPeak_ = ip;
		if (op > outPeak_.load ()) outPeak_ = op;
	}
	if (task) AvRevertMmThreadCharacteristics (task);
}

} // namespace MadoiHost
