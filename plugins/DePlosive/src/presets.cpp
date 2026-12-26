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

namespace DePlosive {

namespace {
constexpr int kCount = kNumParams - kFirstSavedParam;

// 強さ %, 敏感さ %(検出する低域だけを聞くはプリセットでは常にオフ)
Preset make (const wchar_t* name, double strength, double sens)
{
	Preset p;
	p.name = name;
	const double v[kCount] = {strength, sens, 0.0};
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
	    make (Madoi::tr (L"控えめ(ポップガード併用、弱い吹かれ)", L"Light (with pop filter, weak pops)"), 35.0, 40.0),
	    make (Madoi::tr (L"標準(歌収録・歌枠)", L"Standard (singing / live)"), 60.0, 50.0),
	    make (Madoi::tr (L"強め(近いマイクで吹かれが強い)", L"Strong (close mic, heavy pops)"), 85.0, 65.0),
	    make (Madoi::tr (L"話し声", L"Talk"), 50.0, 55.0),
	};
	return presets;
}

std::wstring userPresetDir (bool create)
{
	PWSTR base = nullptr;
	std::wstring dir;
	if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_RoamingAppData, 0, nullptr, &base)))
		dir = std::wstring (base) + L"\\MadoiProject\\MadoiDePlosive\\Presets";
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
	HANDLE h = FindFirstFileW ((dir + L"\\*.mdps").c_str (), &fd);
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

// 形式: 1 行目 "MadoiDePlosive preset 1"、以降 "p<ID>=<値>"(UTF-8 / ASCII)
bool savePresetFile (const std::wstring& path, const Preset& p)
{
	FILE* fp = _wfopen (path.c_str (), L"wb");
	if (!fp)
		return false;
	fprintf (fp, "MadoiDePlosive preset 1\r\n");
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
			header = std::strncmp (line, "MadoiDePlosive preset", 21) == 0;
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

} // namespace DePlosive
