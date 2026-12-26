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

namespace Comp {

namespace {
constexpr int kCount = kNumParams - kFirstSavedParam;

// しきい値, 比率, ニー, アタック, リリース, メイクアップ, RMS か, Mix, 検出の低域カット
Preset make (const wchar_t* name, double thr, double ratio, double knee, double atk, double rel, double makeup,
             bool rms = false, double mix = 100.0, double hpf = 20.0)
{
	Preset p;
	p.name = name;
	const double v[kCount] = {thr, ratio, knee, atk, rel, makeup, rms ? 1.0 : 0.0, mix, hpf};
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
	    // 配信向け(声の大小をならす。検出の低域カットでマイクの吹かれ・机の振動に反応しにくく)
	    make (Madoi::tr (L"配信トーク(軽め)", L"Stream talk (light)"), -24.0, 3.0, 10.0, 8.0, 150.0, 4.0, true, 100.0, 90.0),
	    make (Madoi::tr (L"配信トーク(しっかり)", L"Stream talk (firm)"), -30.0, 4.5, 8.0, 5.0, 120.0, 8.0, true, 100.0, 90.0),
	    make (Madoi::tr (L"配信トーク(パラレル)", L"Stream talk (parallel)"), -36.0, 8.0, 6.0, 2.0, 80.0, 9.0, false, 45.0, 90.0),
	    // 歌・2mix 向け(一般的な設定例を参考にした)
	    make (Madoi::tr (L"ボーカル・バラード", L"Vocal: ballad"), -15.6, 12.2, 6.1, 2.6, 127.6, 3.0),
	    make (Madoi::tr (L"ボーカル・ポップス", L"Vocal: pop"), -19.5, 5.8, 8.8, 8.6, 53.6, 4.0),
	    make (Madoi::tr (L"ボーカル・ロック", L"Vocal: rock"), -19.5, 8.1, 10.8, 8.1, 32.5, 5.2),
	    make (Madoi::tr (L"2mix ポップス・ナチュラル", L"2mix pop: natural"), -12.3, 4.2, 13.0, 7.0, 32.5, 1.6),
	    make (Madoi::tr (L"2mix ポップス・音圧アップ", L"2mix pop: louder"), -16.2, 3.8, 10.2, 15.1, 161.2, 4.0),
	    make (Madoi::tr (L"2mix リバーブ強調", L"2mix: reverb emphasis"), -17.7, 2.3, 10.3, 152.9, 1200.0, 3.4),
	    make (Madoi::tr (L"2mix ロック・ナチュラル", L"2mix rock: natural"), -8.1, 3.7, 16.5, 7.7, 63.3, 2.0),
	    make (Madoi::tr (L"2mix ロック・音圧アップ", L"2mix rock: louder"), -11.7, 7.7, 17.5, 3.6, 29.4, 4.8),
	};
	return presets;
}

std::wstring userPresetDir (bool create)
{
	PWSTR base = nullptr;
	std::wstring dir;
	if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_RoamingAppData, 0, nullptr, &base)))
		dir = std::wstring (base) + L"\\MadoiProject\\MadoiComp\\Presets";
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
	HANDLE h = FindFirstFileW ((dir + L"\\*.mcmp").c_str (), &fd);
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

// 形式: 1 行目 "MadoiComp preset 1"、以降 "p<ID>=<値>"(UTF-8 / ASCII)
bool savePresetFile (const std::wstring& path, const Preset& p)
{
	FILE* fp = _wfopen (path.c_str (), L"wb");
	if (!fp)
		return false;
	fprintf (fp, "MadoiComp preset 1\r\n");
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
			header = std::strncmp (line, "MadoiComp preset", 16) == 0;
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

} // namespace Comp
