// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
// MadoiRender: WAV の読み書き(PCM 16/24/32bit・浮動小数 32/64bit を読み、32bit 浮動小数で書く)
#pragma once

#include <string>
#include <vector>

namespace MadoiRender {

struct Wav
{
	int sampleRate = 0;
	std::vector<std::vector<float>> ch; // ch[チャンネル][サンプル]

	int channels () const { return static_cast<int> (ch.size ()); }
	size_t frames () const { return ch.empty () ? 0 : ch[0].size (); }
};

bool readWav (const std::wstring& path, Wav& wav, std::wstring& err);
bool writeWav (const std::wstring& path, const Wav& wav, std::wstring& err);

} // namespace MadoiRender
