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

namespace VoiceChanger {

namespace {
constexpr int kCount = kNumParams - kFirstSavedParam;

// ピッチ, フォルマント, きしみ声の持ち上げ, H1, H2, 胸声, 高域, 息, 低域カット(ミックスは 100%)
Preset make (const wchar_t* name, double pitch, double formant, double lift, double h1, double h2, double low,
             double high, double breath, double hpf)
{
	Preset p;
	p.name = name;
	const double v[kCount] = {pitch, formant, lift, h1, h2, low, high, breath, hpf, 100.0};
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
	    // 初期値 = voicelab の試聴で良好だった T3(+16 半音、フォルマント ×1.10)
	    defaultPreset (),
	    make (Madoi::tr (L"T4(低域を削らない、低域カット ×0.5)", L"T4 (keep lows, low cut ×0.5)"), 16.0, 1.10, 50.0, 3.0, -4.0, 0.0, -4.0, -30.0, 0.50),
	    make (Madoi::tr (L"控えめ(+12 半音、×1.05)", L"Subtle (+12 st, ×1.05)"), 12.0, 1.05, 50.0, 3.0, -4.0, -3.0, -4.0, -30.0, 0.70),
	    make (Madoi::tr (L"高め(+19 半音、×1.15)", L"Higher (+19 st, ×1.15)"), 19.0, 1.15, 50.0, 3.0, -4.0, -3.0, -4.0, -30.0, 0.70),
	    make (Madoi::tr (L"歌・グライド(きしみ声を持ち上げない)", L"Singing / glide (no creak lift)"), 16.0, 1.10, 0.0, 3.0, -4.0, -3.0, -4.0, -30.0, 0.70),
	    make (Madoi::tr (L"変換のみ(音色の調整なし)", L"Convert only (no tone shaping)"), 16.0, 1.10, 50.0, 0.0, 0.0, 0.0, 0.0, -60.0, 0.70),
	};
	return presets;
}

std::wstring userPresetDir (bool create)
{
	PWSTR base = nullptr;
	std::wstring dir;
	if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_RoamingAppData, 0, nullptr, &base)))
		dir = std::wstring (base) + L"\\MadoiProject\\MadoiVoiceChanger\\Presets";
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
	HANDLE h = FindFirstFileW ((dir + L"\\*.mvch").c_str (), &fd);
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

// 形式: 1 行目 "MadoiVoiceChanger preset 1"、以降 "p<ID>=<値>"(UTF-8 / ASCII)
bool savePresetFile (const std::wstring& path, const Preset& p)
{
	FILE* fp = _wfopen (path.c_str (), L"wb");
	if (!fp)
		return false;
	fprintf (fp, "MadoiVoiceChanger preset 1\r\n");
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
			header = std::strncmp (line, "MadoiVoiceChanger preset", 24) == 0;
			if (!header)
				break;
			continue;
		}
		int id = 0;
		double v = 0.0;
		if (std::sscanf (line, "p%d=%lf", &id, &v) == 2 && id >= static_cast<int> (kFirstSavedParam) && id < kNumParams)
			p.values[id - kFirstSavedParam] = specOf (static_cast<Steinberg::Vst::ParamID> (id)).clamp (v);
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

} // namespace VoiceChanger
