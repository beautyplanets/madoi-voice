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

namespace Doubler {

namespace {
constexpr int kCount = kNumParams - kFirstSavedParam;

// 声の数, 遅れ, 差, 音程の揺れ, 揺れの速さ, 広がり, レベル, 低域カット, 高域カット
Preset make (const wchar_t* name, double voices, double delay, double spread, double pitch, double rate, double width,
             double level, double lowCut, double highCut)
{
	Preset p;
	p.name = name;
	const double v[kCount] = {voices, delay, spread, pitch, rate, width, level, lowCut, highCut};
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
	    make (Madoi::tr (L"自然なダブル(控えめ)", L"Natural double (subtle)"), 2, 18.0, 6.0, 5.0, 0.6, 70.0, -9.0, 150.0, 9000.0),
	    make (Madoi::tr (L"歌の厚み", L"Thicker vocals"), 2, 22.0, 10.0, 9.0, 0.8, 90.0, -5.0, 180.0, 10000.0),
	    make (Madoi::tr (L"合唱っぽく", L"Choir-like"), 4, 26.0, 9.0, 14.0, 1.0, 100.0, -4.0, 200.0, 8000.0),
	    make (Madoi::tr (L"広がりだけ(音程の揺れなし)", L"Width only (no pitch drift)"), 2, 14.0, 8.0, 0.0, 0.8, 100.0, -8.0, 150.0, 12000.0),
	    make (Madoi::tr (L"コーラス風", L"Chorus-like"), 1, 12.0, 0.0, 18.0, 1.5, 0.0, -6.0, 100.0, 12000.0),
	};
	return presets;
}

std::wstring userPresetDir (bool create)
{
	PWSTR base = nullptr;
	std::wstring dir;
	if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_RoamingAppData, 0, nullptr, &base)))
		dir = std::wstring (base) + L"\\MadoiProject\\MadoiDoubler\\Presets";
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
	HANDLE h = FindFirstFileW ((dir + L"\\*.mdbl").c_str (), &fd);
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

// 形式: 1 行目 "MadoiDoubler preset 1"、以降 "p<ID>=<値>"(UTF-8 / ASCII)
bool savePresetFile (const std::wstring& path, const Preset& p)
{
	FILE* fp = _wfopen (path.c_str (), L"wb");
	if (!fp)
		return false;
	fprintf (fp, "MadoiDoubler preset 1\r\n");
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
			header = std::strncmp (line, "MadoiDoubler preset", 16) == 0;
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

} // namespace Doubler
