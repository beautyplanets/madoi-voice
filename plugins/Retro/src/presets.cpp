// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "presets.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include "lang.h"

namespace Retro {

namespace {
constexpr int kCount = kNumParams - kFirstSavedParam;

// 低音, 低音の周波数, 耳あたり, 耳あたりの周波数, 温かみ, やわらかさ, 広がり
Preset make (const wchar_t* name, double bass, double bassHz, double harsh, double harshHz, double warmth, double soft,
             double width)
{
	Preset p;
	p.name = name;
	const double v[kCount] = {bass, bassHz, harsh, harshHz, warmth, soft, width, 100.0};
	std::copy (v, v + kCount, p.values);
	return p;
}
} // namespace

Preset defaultPreset ()
{
	Preset p;
	p.name = Madoi::tr (L"初期値", L"Default");
	for (int i = 0; i < kCount; ++i)
		p.values[i] = specOf (static_cast<Steinberg::Vst::ParamID> (kFirstSavedParam + i)).def;
	return p;
}

const std::vector<Preset>& builtinPresets ()
{
	static const std::vector<Preset> presets = {
	    defaultPreset (),
	    // 音源ごとの出発点(サンプル曲の測定から決めた値。耳で詰めたものではない)
	    //  エミュレーターの出力はもともと高域が少なく、低音も十分なことが多いので、
	    //  やわらかさ・低音は控えめにし、モノラルが多い PSG / FM には広がりを付ける
	    make (Madoi::tr (L"8bit パソコン(矩形波)", L"8-bit computer (square wave)"), 3.0, 110.0, -3.0, 3000.0, 25.0, 12000.0, 55.0),
	    make (Madoi::tr (L"8bit パソコン(FM 音源)", L"8-bit computer (FM)"), 2.0, 100.0, -1.5, 3500.0, 30.0, 20000.0, 50.0),
	    make (Madoi::tr (L"16bit パソコン(FM + 矩形波、ステレオ)", L"16-bit computer (FM + square, stereo)"), 2.0, 100.0, -1.5, 3500.0, 30.0, 20000.0, 30.0),
	    make (Madoi::tr (L"8bit パソコン(矩形波 + 波形メモリ)", L"8-bit computer (square + wavetable)"), 3.0, 120.0, -3.0, 3200.0, 25.0, 14000.0, 55.0),
	    make (Madoi::tr (L"8bit 家庭用ゲーム機(矩形波 + 三角波)", L"8-bit console (pulse + triangle)"), 4.0, 100.0, -3.0, 2800.0, 20.0, 12000.0, 50.0),
	    make (Madoi::tr (L"携帯ゲーム機", L"Handheld console"), 5.0, 120.0, -3.0, 2500.0, 30.0, 10000.0, 50.0),
	    make (Madoi::tr (L"アーケード(FM 音源)", L"Arcade (FM)"), 2.0, 90.0, -1.0, 4000.0, 35.0, 20000.0, 35.0),
	    make (Madoi::tr (L"控えめ(音色だけ整える)", L"Subtle (tone only)"), 1.5, 120.0, -1.5, 3200.0, 15.0, 20000.0, 0.0),
	};
	return presets;
}

std::wstring userPresetDir (bool create)
{
	PWSTR base = nullptr;
	std::wstring dir;
	if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_RoamingAppData, 0, nullptr, &base)))
		dir = std::wstring (base) + L"\\MadoiProject\\MadoiRetro\\Presets";
	CoTaskMemFree (base);
	if (create && !dir.empty ())
		SHCreateDirectoryExW (nullptr, dir.c_str (), nullptr);
	return dir;
}

std::vector<std::wstring> listUserPresets ()
{
	std::vector<std::wstring> out;
	const std::wstring dir = userPresetDir (false);
	if (dir.empty ())
		return out;
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW ((dir + L"\\*.mrtr").c_str (), &fd);
	if (h == INVALID_HANDLE_VALUE)
		return out;
	do
	{
		if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
			out.push_back (dir + L"\\" + fd.cFileName);
	} while (FindNextFileW (h, &fd));
	FindClose (h);
	std::sort (out.begin (), out.end ());
	return out;
}

// 形式: 1 行目 "MadoiRetro preset 1"、以降 "p<ID>=<値>"(UTF-8 / ASCII)
bool savePresetFile (const std::wstring& path, const Preset& p)
{
	FILE* fp = _wfopen (path.c_str (), L"wb");
	if (!fp)
		return false;
	fprintf (fp, "MadoiRetro preset 1\r\n");
	for (int i = 0; i < kCount; ++i)
		fprintf (fp, "p%d=%.6g\r\n", kFirstSavedParam + i, p.values[i]);
	const bool ok = ferror (fp) == 0;
	fclose (fp);
	return ok;
}

bool loadPresetFile (const std::wstring& path, Preset& p)
{
	FILE* fp = _wfopen (path.c_str (), L"rb");
	if (!fp)
		return false;
	char line[256];
	bool header = false;
	p = defaultPreset ();
	while (fgets (line, sizeof (line), fp))
	{
		if (!header)
		{
			header = std::strncmp (line, "MadoiRetro preset", 17) == 0;
			if (!header)
				break;
			continue;
		}
		int id = 0;
		double v = 0.0;
		if (std::sscanf (line, "p%d=%lf", &id, &v) == 2 && id >= static_cast<int> (kFirstSavedParam) && id < kNumParams)
			p.values[id - kFirstSavedParam] =
			    specOf (static_cast<Steinberg::Vst::ParamID> (id)).clamp (v);
	}
	fclose (fp);
	if (!header)
		return false;
	// ファイル名(拡張子なし)を名前にする
	const size_t slash = path.find_last_of (L"\\/");
	std::wstring name = path.substr (slash == std::wstring::npos ? 0 : slash + 1);
	const size_t dot = name.find_last_of (L'.');
	p.name = dot == std::wstring::npos ? name : name.substr (0, dot);
	return true;
}

} // namespace Retro
