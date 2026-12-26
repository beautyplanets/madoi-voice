// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
// VoiceChangerWav: WAV ファイルをボイスチェンジャーの音声処理(VoiceEngine)で変換する。
// プラグインと同じ処理を、ホストなしで確かめるための道具。
//
//   VoiceChangerWav <入力.wav> [出力.wav] [--pitch 16] [--formant 1.10] [--compress 0.5]
//                   [--h1 3] [--h2 -4] [--lowshelf -3] [--highshelf -4] [--breath -30] [--hpf 0.7]
//
//   出力を省略すると、入力のフォルダの隣の out_engine\<入力名>.wav に書く。
//   出力は遅延の分を詰めて、入力と時刻をそろえる(32bit float)。

#include "voiceengine.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include <cstdarg>
#include <cwchar>
#include <clocale>

#ifdef _WIN32
#include <direct.h>
#include <fcntl.h>
#include <io.h>
#include <windows.h>
using PathString = std::wstring;
#define PATH_LIT(x) L##x
static FILE* openFile (const PathString& p, const wchar_t* mode) { return _wfopen (p.c_str (), mode); }
static void makeDir (const PathString& p) { _wmkdir (p.c_str ()); }
static std::string narrow (const PathString& p)
{
	const int n = WideCharToMultiByte (CP_UTF8, 0, p.c_str (), -1, nullptr, 0, nullptr, nullptr);
	std::string s (n > 0 ? n - 1 : 0, '\0');
	if (n > 1)
		WideCharToMultiByte (CP_UTF8, 0, p.c_str (), -1, &s[0], n, nullptr, nullptr);
	return s;
}
static std::wstring wide (const PathString& p) { return p; }
#define MODE_RB L"rb"
#define MODE_WB L"wb"
#else
#include <sys/stat.h>
using PathString = std::string;
#define PATH_LIT(x) x
static FILE* openFile (const PathString& p, const char* mode) { return std::fopen (p.c_str (), mode); }
static void makeDir (const PathString& p) { mkdir (p.c_str (), 0755); }
static std::string narrow (const PathString& p) { return p; }
static std::wstring wide (const PathString& p)
{
	std::wstring w (p.size () + 1, L'\0');
	const size_t n = std::mbstowcs (&w[0], p.c_str (), w.size ());
	w.resize (n == static_cast<size_t> (-1) ? 0 : n);
	return w;
}
#define MODE_RB "rb"
#define MODE_WB "wb"
#endif

namespace {

// 表示はすべてワイド文字で(ソースは BOM 付き UTF-8、/utf-8 なしでも日本語が化けないように)
void say (const wchar_t* fmt, ...)
{
	va_list ap;
	va_start (ap, fmt);
	std::vfwprintf (stdout, fmt, ap);
	va_end (ap);
	std::fflush (stdout);
}

struct Wav
{
	int sampleRate = 0;
	std::vector<float> mono;
};

uint32_t rd32 (const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t> (p[3]) << 24); }
uint16_t rd16 (const unsigned char* p) { return static_cast<uint16_t> (p[0] | (p[1] << 8)); }

bool readWav (const PathString& path, Wav& w, std::wstring& err)
{
	FILE* fp = openFile (path, MODE_RB);
	if (!fp)
	{
		err = L"開けません";
		return false;
	}
	std::vector<unsigned char> d;
	unsigned char buf[65536];
	size_t n;
	while ((n = std::fread (buf, 1, sizeof (buf), fp)) > 0)
		d.insert (d.end (), buf, buf + n);
	std::fclose (fp);
	if (d.size () < 12 || std::memcmp (d.data (), "RIFF", 4) != 0 || std::memcmp (d.data () + 8, "WAVE", 4) != 0)
	{
		err = L"WAV ではありません";
		return false;
	}
	int fmt = 0, ch = 0, bits = 0;
	const unsigned char* data = nullptr;
	size_t dataLen = 0;
	size_t pos = 12;
	while (pos + 8 <= d.size ())
	{
		const uint32_t len = rd32 (&d[pos + 4]);
		const unsigned char* body = &d[pos + 8];
		const size_t avail = d.size () - (pos + 8);
		if (std::memcmp (&d[pos], "fmt ", 4) == 0 && len >= 16)
		{
			fmt = rd16 (body);
			ch = rd16 (body + 2);
			w.sampleRate = static_cast<int> (rd32 (body + 4));
			bits = rd16 (body + 14);
			if (fmt == 0xFFFE && len >= 26)
				fmt = rd16 (body + 24); // WAVE_FORMAT_EXTENSIBLE: サブフォーマットの先頭 2 バイト
		}
		else if (std::memcmp (&d[pos], "data", 4) == 0)
		{
			data = body;
			dataLen = len < avail ? len : avail;
		}
		pos += 8 + len + (len & 1);
	}
	if (!data || ch <= 0 || w.sampleRate <= 0)
	{
		err = L"fmt / data が見つかりません";
		return false;
	}
	const int bps = bits / 8;
	if (!((fmt == 1 && (bits == 16 || bits == 24 || bits == 32)) || (fmt == 3 && bits == 32)))
	{
		err = L"対応していない形式です(16 / 24 / 32bit PCM、32bit float に対応)";
		return false;
	}
	const size_t frames = dataLen / (static_cast<size_t> (bps) * ch);
	w.mono.resize (frames);
	for (size_t i = 0; i < frames; ++i)
	{
		double acc = 0.0;
		for (int c = 0; c < ch; ++c)
		{
			const unsigned char* p = data + (i * ch + c) * bps;
			double v;
			if (fmt == 3)
			{
				float f;
				std::memcpy (&f, p, 4);
				v = f;
			}
			else if (bits == 16)
				v = static_cast<int16_t> (rd16 (p)) / 32768.0;
			else if (bits == 24)
			{
				int32_t s = p[0] | (p[1] << 8) | (p[2] << 16);
				if (s & 0x800000)
					s |= ~0xFFFFFF;
				v = s / 8388608.0;
			}
			else
				v = static_cast<int32_t> (rd32 (p)) / 2147483648.0;
			acc += v;
		}
		w.mono[i] = static_cast<float> (acc / ch);
	}
	return true;
}

bool writeWavFloat (const PathString& path, int sr, const std::vector<float>& x)
{
	FILE* fp = openFile (path, MODE_WB);
	if (!fp)
		return false;
	auto w32 = [fp] (uint32_t v) { unsigned char b[4] = {static_cast<unsigned char> (v), static_cast<unsigned char> (v >> 8), static_cast<unsigned char> (v >> 16), static_cast<unsigned char> (v >> 24)}; std::fwrite (b, 1, 4, fp); };
	auto w16 = [fp] (uint16_t v) { unsigned char b[2] = {static_cast<unsigned char> (v), static_cast<unsigned char> (v >> 8)}; std::fwrite (b, 1, 2, fp); };
	const uint32_t dataLen = static_cast<uint32_t> (x.size () * 4);
	std::fwrite ("RIFF", 1, 4, fp);
	w32 (36 + dataLen);
	std::fwrite ("WAVEfmt ", 1, 8, fp);
	w32 (16);
	w16 (3);
	w16 (1);
	w32 (static_cast<uint32_t> (sr));
	w32 (static_cast<uint32_t> (sr * 4));
	w16 (4);
	w16 (32);
	std::fwrite ("data", 1, 4, fp);
	w32 (dataLen);
	std::fwrite (x.data (), 4, x.size (), fp);
	const bool ok = std::ferror (fp) == 0;
	std::fclose (fp);
	return ok;
}

PathString defaultOutput (const PathString& in)
{
	size_t slash = in.find_last_of (PATH_LIT ("\\/"));
	PathString dir = slash == PathString::npos ? PathString (PATH_LIT (".")) : in.substr (0, slash);
	PathString name = slash == PathString::npos ? in : in.substr (slash + 1);
	const size_t dot = name.find_last_of (PATH_LIT ('.'));
	if (dot != PathString::npos)
		name = name.substr (0, dot);
	// 入力のフォルダの隣(voicelab なら in の隣)の out_engine
	size_t up = dir.find_last_of (PATH_LIT ("\\/"));
	PathString parent = up == PathString::npos ? PathString (PATH_LIT (".")) : dir.substr (0, up);
#ifdef _WIN32
	PathString outDir = parent + L"\\out_engine";
	makeDir (outDir);
	return outDir + L"\\" + name + L".wav";
#else
	PathString outDir = parent + "/out_engine";
	makeDir (outDir);
	return outDir + "/" + name + ".wav";
#endif
}

} // namespace

#ifdef _WIN32
int wmain (int argc, wchar_t** argv)
{
	_setmode (_fileno (stdout), _O_U16TEXT);
#else
int main (int argc, char** argv)
{
	std::setlocale (LC_ALL, "");
#endif
	VoiceChanger::EngineParams p;
	std::vector<PathString> files;
	for (int i = 1; i < argc; ++i)
	{
		const std::string a = narrow (argv[i]);
		auto num = [&] (double& v) {
			if (i + 1 < argc)
				v = std::atof (narrow (argv[++i]).c_str ());
		};
		if (a == "--pitch") num (p.pitchSt);
		else if (a == "--formant") num (p.formant);
		else if (a == "--compress") num (p.lowCompress);
		else if (a == "--h1") num (p.h1Db);
		else if (a == "--h2") num (p.h2Db);
		else if (a == "--lowshelf") num (p.lowShelfDb);
		else if (a == "--highshelf") num (p.highShelfDb);
		else if (a == "--breath") num (p.breathDb);
		else if (a == "--hpf") num (p.hpfRatio);
		else if (a == "--breathhz") num (p.breathHz);
		else if (a == "--jitter") num (p.jitterPct);
		else if (a == "--shimmer") num (p.shimmerDb);
		else files.push_back (argv[i]);
	}
	if (files.empty ())
	{
		say (L"使い方: VoiceChangerWav <入力.wav> [出力.wav] [--pitch 16] [--formant 1.10] ...\n"
		     L"  WAV をドラッグ&ドロップしてもよい(出力は入力フォルダの隣の out_engine)\n");
		return 1;
	}
	// 2 つ目が .wav で存在しなければ出力名とみなす(1 つ目だけ変換)
	std::vector<std::pair<PathString, PathString>> jobs;
	if (files.size () == 2)
	{
		FILE* t = openFile (files[1], MODE_RB);
		if (!t)
			jobs.push_back ({files[0], files[1]});
		else
			std::fclose (t);
	}
	if (jobs.empty ())
		for (auto& f : files)
			jobs.push_back ({f, defaultOutput (f)});

	int failures = 0;
	for (auto& job : jobs)
	{
		Wav w;
		std::wstring err;
		say (L"%ls\n", wide (job.first).c_str ());
		if (!readWav (job.first, w, err))
		{
			say (L"  読めません: %ls\n", err.c_str ());
			++failures;
			continue;
		}
		VoiceChanger::VoiceEngine eng;
		eng.prepare (w.sampleRate);
		eng.setParams (p);
		eng.reset ();
		const int lat = eng.latencySamples ();
		say (L"  %d Hz, %.2f 秒, 遅延 %d サンプル(%.1f ms)\n  ", w.sampleRate,
		             w.mono.size () / static_cast<double> (w.sampleRate), lat, 1000.0 * lat / w.sampleRate);
		std::vector<float> in (w.mono);
		in.resize (w.mono.size () + lat, 0.0f);
		std::vector<float> out (in.size (), 0.0f);
		const int block = 480;
		const auto t0 = std::chrono::steady_clock::now ();
		size_t dots = 0;
		for (size_t s = 0; s < in.size (); s += block)
		{
			const int n = static_cast<int> (std::min<size_t> (block, in.size () - s));
			eng.process (in.data () + s, out.data () + s, n);
			const size_t want = (s + n) * 40 / in.size ();
			for (; dots < want; ++dots)
				say (L".");
		}
		const double sec = std::chrono::duration<double> (std::chrono::steady_clock::now () - t0).count ();
		std::vector<float> y (out.begin () + lat, out.end ());
		float peak = 0.0f;
		for (float v : y)
			peak = std::max (peak, std::fabs (v));
		say (L" 完了\n  処理時間 %.2f 秒(実時間の %.0f%%)、合成の遅れ %d 回、ピーク %.2f\n", sec,
		             100.0 * sec / (w.mono.size () / static_cast<double> (w.sampleRate)), eng.underruns (), peak);
		if (!writeWavFloat (job.second, w.sampleRate, y))
		{
			say (L"  書けません: %ls\n", wide (job.second).c_str ());
			++failures;
			continue;
		}
		say (L"  → %ls\n", wide (job.second).c_str ());
	}
	return failures ? 2 : 0;
}
