// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "wavio.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace MadoiRender {

namespace {
struct FileCloser
{
	FILE* f;
	~FileCloser () { if (f) fclose (f); }
};

uint16_t u16 (const unsigned char* p) { return static_cast<uint16_t> (p[0] | (p[1] << 8)); }
uint32_t u32 (const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<uint32_t> (p[3]) << 24); }
} // namespace

bool readWav (const std::wstring& path, Wav& wav, std::wstring& err)
{
	FILE* f = _wfopen (path.c_str (), L"rb");
	if (!f)
	{
		err = L"WAV を開けません: " + path;
		return false;
	}
	FileCloser fc {f};
	unsigned char hdr[12];
	if (fread (hdr, 1, 12, f) != 12 || memcmp (hdr, "RIFF", 4) != 0 || memcmp (hdr + 8, "WAVE", 4) != 0)
	{
		err = L"WAV ではありません: " + path;
		return false;
	}
	int fmtTag = 0, channels = 0, bits = 0;
	uint32_t rate = 0;
	bool haveFmt = false;
	for (;;)
	{
		unsigned char ck[8];
		if (fread (ck, 1, 8, f) != 8) break;
		uint32_t size = u32 (ck + 4);
		if (memcmp (ck, "fmt ", 4) == 0)
		{
			std::vector<unsigned char> b (size);
			if (fread (b.data (), 1, size, f) != size || size < 16) break;
			fmtTag = u16 (&b[0]);
			channels = u16 (&b[2]);
			rate = u32 (&b[4]);
			bits = u16 (&b[14]);
			if (fmtTag == 0xFFFE && size >= 26) fmtTag = u16 (&b[24]); // WAVE_FORMAT_EXTENSIBLE のサブフォーマット
			haveFmt = true;
			if (size & 1) fseek (f, 1, SEEK_CUR);
		}
		else if (memcmp (ck, "data", 4) == 0)
		{
			if (!haveFmt)
			{
				err = L"fmt チャンクがありません: " + path;
				return false;
			}
			bool isFloat = fmtTag == 3;
			if (!(fmtTag == 1 && (bits == 16 || bits == 24 || bits == 32)) && !(isFloat && (bits == 32 || bits == 64)))
			{
				err = L"未対応の WAV 形式です(PCM 16/24/32bit と浮動小数 32/64bit のみ): " + path;
				return false;
			}
			if (channels < 1 || channels > 8)
			{
				err = L"チャンネル数が未対応です: " + path;
				return false;
			}
			int bps = bits / 8;
			size_t frames = size / (static_cast<size_t> (bps) * channels);
			std::vector<unsigned char> raw (frames * bps * channels);
			size_t got = fread (raw.data (), 1, raw.size (), f);
			frames = got / (static_cast<size_t> (bps) * channels);
			wav.sampleRate = static_cast<int> (rate);
			wav.ch.assign (channels, std::vector<float> (frames));
			const unsigned char* p = raw.data ();
			for (size_t i = 0; i < frames; ++i)
				for (int c = 0; c < channels; ++c, p += bps)
				{
					float v = 0.f;
					if (isFloat && bits == 32) { float x; memcpy (&x, p, 4); v = x; }
					else if (isFloat) { double x; memcpy (&x, p, 8); v = static_cast<float> (x); }
					else if (bits == 16) v = static_cast<int16_t> (u16 (p)) / 32768.f;
					else if (bits == 24)
					{
						int32_t x = (p[0] << 8) | (p[1] << 16) | (p[2] << 24);
						v = static_cast<float> (x / 2147483648.0);
					}
					else v = static_cast<float> (static_cast<int32_t> (u32 (p)) / 2147483648.0);
					wav.ch[c][i] = v;
				}
			return true;
		}
		else
			fseek (f, static_cast<long> (size + (size & 1)), SEEK_CUR);
	}
	err = L"data チャンクがありません: " + path;
	return false;
}

bool writeWav (const std::wstring& path, const Wav& wav, std::wstring& err)
{
	FILE* f = _wfopen (path.c_str (), L"wb");
	if (!f)
	{
		err = L"書き込めません: " + path;
		return false;
	}
	FileCloser fc {f};
	const uint32_t ch = static_cast<uint32_t> (wav.channels ());
	const uint32_t frames = static_cast<uint32_t> (wav.frames ());
	const uint32_t dataBytes = frames * ch * 4;
	auto w32 = [f] (uint32_t v) { fwrite (&v, 4, 1, f); };
	auto w16 = [f] (uint16_t v) { fwrite (&v, 2, 1, f); };
	fwrite ("RIFF", 1, 4, f);
	w32 (36 + dataBytes);
	fwrite ("WAVEfmt ", 1, 8, f);
	w32 (16);
	w16 (3); // IEEE float
	w16 (static_cast<uint16_t> (ch));
	w32 (static_cast<uint32_t> (wav.sampleRate));
	w32 (static_cast<uint32_t> (wav.sampleRate) * ch * 4);
	w16 (static_cast<uint16_t> (ch * 4));
	w16 (32);
	fwrite ("data", 1, 4, f);
	w32 (dataBytes);
	std::vector<float> inter (static_cast<size_t> (frames) * ch);
	for (uint32_t i = 0; i < frames; ++i)
		for (uint32_t c = 0; c < ch; ++c) inter[static_cast<size_t> (i) * ch + c] = wav.ch[c][i];
	if (fwrite (inter.data (), 4, inter.size (), f) != inter.size ())
	{
		err = L"書き込みに失敗しました: " + path;
		return false;
	}
	return true;
}

} // namespace MadoiRender
