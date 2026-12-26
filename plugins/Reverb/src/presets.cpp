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

namespace Reverb {

namespace {
constexpr int kCount = kNumParams - kFirstSavedParam;

// 部屋の大きさ, 距離, Dimension, Link, Balance, 残響時間, プリディレイ, 密度,
// 反射の低域カット, 残響シェルフ, 反射の吸収, 高域の周波数, 低域の境目, 低域の倍率, 高域の倍率, 高域の境目,
// 原音 オン/ゲイン, 反射 オン/ゲイン, 残響 オン/ゲイン
Preset make (const wchar_t* name, double room, double dist, double dim, bool link, double bal, double decay,
             double pre, double dens, double shelf, double absorb, double hiFreq, double lfFreq, double lfRatio,
             double hfRatio, double hfFreq)
{
	Preset p;
	p.name = name;
	const double v[kCount] = {room,  dist,   dim,     link ? 1.0 : 0.0, bal,     decay, pre, dens,
	                          16.0,  shelf,  absorb,  hiFreq,           lfFreq,  lfRatio, hfRatio, hfFreq,
	                          1.0,   0.0,    1.0,     0.0,              1.0,     0.0,
	                          Madoi::kSpecDuckAmount.def, Madoi::kSpecDuckSens.def, Madoi::kSpecDuckRelease.def}; // ダッキングは無効のまま
	std::copy (v, v + kCount, p.values);
	return p;
}
} // namespace

Preset defaultPreset ()
{
	Preset p;
	p.name = Madoi::tr (L"初期値(配信ナチュラル)", L"Default (natural for streaming)");
	for (int i = 0; i < kCount; ++i)
		p.values[i] = specOf (static_cast<Steinberg::Vst::ParamID> (kFirstSavedParam + i)).def;
	return p;
}

const std::vector<Preset>& builtinPresets ()
{
	static const std::vector<Preset> presets = {
	    // 用途ごとに部屋の寸法(幅×奥行×高さ)と距離を決め、しゃべりと歌の録音で響きの量・明瞭さ・帯域の割合を測って合わせた。
	    // 番号で保存されるので、並べ替えないこと(追加は末尾に)
	    defaultPreset (),
	    make (Madoi::tr (L"声を包む広がり", L"Wide vocal ambience"), 7344, 8.20, 3.70, false, -10.5, 0.6, 56.0, 0.70, -5.5, -1.5, 5000, 180, 1.00, 0.35, 5500),
	    make (Madoi::tr (L"歌声に艶(短い響き)", L"Vocal sheen (short tail)"), 2800, 3.60, 2.30, true, 8.5, 1.2, 70.0, 0.75, -1.0, -5.0, 2200, 220, 0.75, 0.55, 6000),
	    make (Madoi::tr (L"明るく密な響き", L"Bright and dense"), 3872, 6.40, 2.40, true, 11.0, 2.9, 80.0, 0.90, -0.5, -4.5, 2400, 240, 0.75, 0.36, 6500),
	    make (Madoi::tr (L"録音部屋(広め)", L"Recording room (larger)"), 1200, 5.40, 2.70, true, 11.0, 0.7, 53.0, 0.95, -2.5, -5.0, 2500, 280, 1.05, 0.45, 4500),
	    make (Madoi::tr (L"録音部屋(狭め)", L"Recording room (smaller)"), 168, 2.10, 2.80, true, 4.5, 0.42, 27.6, 0.75, -2.5, -4.5, 2500, 300, 1.10, 0.25, 7000),
	    make (Madoi::tr (L"すぐ近くに壁", L"Close walls"), 396, 1.30, 2.20, true, 1.0, 0.65, 36.7, 0.80, -4.0, -5.0, 2200, 240, 0.90, 0.45, 4500),
	    make (Madoi::tr (L"お風呂で鼻歌", L"Humming in the bath"), 42, 3.10, 3.60, true, 9.0, 1.15, 19.0, 0.25, -3.0, -1.5, 2200, 300, 0.70, 1.05, 4200),
	    make (Madoi::tr (L"ライブハウス", L"Live venue"), 4488, 8.00, 3.30, true, 8.5, 1.35, 87.0, 0.90, -3.5, -5.0, 3600, 420, 1.20, 0.45, 6200),
	    make (Madoi::tr (L"歌のステージ", L"Vocal stage"), 4536, 5.20, 2.80, true, 11.4, 2.0, 83.0, 0.90, -2.5, -4.5, 5400, 480, 1.15, 0.46, 4500),
	    make (Madoi::tr (L"石造りの大空間", L"Vast stone space"), 17280, 21.00, 2.80, true, 9.5, 6.2, 130.0, 0.90, -4.5, -5.0, 2200, 1000, 1.10, 0.36, 3400),
	};
	return presets;
}

std::wstring userPresetDir (bool create)
{
	PWSTR base = nullptr;
	std::wstring dir;
	if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_RoamingAppData, 0, nullptr, &base)))
		dir = std::wstring (base) + L"\\MadoiProject\\MadoiReverb\\Presets";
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
	HANDLE h = FindFirstFileW ((dir + L"\\*.mrvb").c_str (), &fd);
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

// 形式: 1 行目 "MadoiReverb preset 1"、以降 "p<ID>=<値>"(UTF-8 / ASCII)
bool savePresetFile (const std::wstring& path, const Preset& p)
{
	FILE* fp = _wfopen (path.c_str (), L"wb");
	if (!fp)
		return false;
	fprintf (fp, "MadoiReverb preset 1\r\n");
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
			header = std::strncmp (line, "MadoiReverb preset", 18) == 0;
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

} // namespace Reverb
