// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "presets.h"
#include "lang.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace Chorus {

namespace {
constexpr int kCount = kNumParams - kFirstSavedParam;

// モード, 速さ Hz, 深さ %, 遅れ ms, 繰り返し %, 声の数, 広がり %, 割合 %, 低域カット, 高域カット
Preset make (const wchar_t* name, double mode, double rate, double depth, double delay, double fb, double voices,
             double width, double mix, double lowCut, double highCut)
{
	Preset p;
	p.name = name;
	const double v[kCount] = {mode, rate, depth, delay, fb, voices, width, mix, lowCut, highCut};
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
	    make (Madoi::tr (L"やさしいコーラス", L"Gentle chorus"), 0, 0.6, 35.0, 14.0, 0.0, 2, 70.0, 35.0, 150.0, 10000.0),
	    make (Madoi::tr (L"広がるコーラス(3 声)", L"Wide chorus (3 voices)"), 0, 0.9, 55.0, 16.0, 0.0, 3, 100.0, 50.0, 150.0, 12000.0),
	    make (Madoi::tr (L"80 年代風コーラス", L"80s chorus"), 0, 1.6, 60.0, 8.0, 15.0, 1, 100.0, 50.0, 200.0, 9000.0),
	    make (Madoi::tr (L"ゆらゆら(遅い揺れ)", L"Slow shimmer"), 0, 0.15, 80.0, 20.0, 0.0, 2, 80.0, 40.0, 200.0, 8000.0),
	    make (Madoi::tr (L"フランジャー(ジェット)", L"Flanger (jet)"), 1, 0.25, 90.0, 4.0, 70.0, 1, 50.0, 50.0, 20.0, 20000.0),
	    make (Madoi::tr (L"フランジャー(軽め)", L"Flanger (light)"), 1, 0.4, 70.0, 3.0, 35.0, 1, 30.0, 40.0, 20.0, 20000.0),
	    make (Madoi::tr (L"フランジャー(金属的)", L"Flanger (metallic)"), 1, 0.12, 100.0, 6.0, -85.0, 1, 0.0, 50.0, 20.0, 20000.0),
	};
	return presets;
}

std::wstring userPresetDir (bool create)
{
	PWSTR base = nullptr;
	std::wstring dir;
	if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_RoamingAppData, 0, nullptr, &base)))
		dir = std::wstring (base) + L"\\MadoiProject\\MadoiChorus\\Presets";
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
	HANDLE h = FindFirstFileW ((dir + L"\\*.mcho").c_str (), &fd);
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

// 形式: 1 行目 "MadoiChorus preset 1"、以降 "p<ID>=<値>"(UTF-8 / ASCII)
bool savePresetFile (const std::wstring& path, const Preset& p)
{
	FILE* fp = _wfopen (path.c_str (), L"wb");
	if (!fp)
		return false;
	fprintf (fp, "MadoiChorus preset 1\r\n");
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
			header = std::strncmp (line, "MadoiChorus preset", 18) == 0;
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

} // namespace Chorus
