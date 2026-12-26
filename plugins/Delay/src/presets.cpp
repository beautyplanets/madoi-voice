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

namespace Delay {

namespace {
constexpr int kCount = kNumParams - kFirstSavedParam;

// 時間 ms, 音符, BPM, 繰り返し %, エコー dB, ピンポン, 広がり %, 低域カット, 高域カット, ダッキング dB, 揺れ %
// ダッキングは前の版(dB)の値のまま書き、今の量(%)へ直す。敏感さ・戻りは初期値
Preset make (const wchar_t* name, double time, double note, double bpm, double fb, double mix, double pp, double width,
             double lowCut, double highCut, double duckDb, double wobble)
{
	Preset p;
	p.name = name;
	const double v[kCount] = {time,   note,    bpm,   fb,
	                          mix,    pp,      width, lowCut,
	                          highCut, duckDbToAmount (duckDb), wobble, Madoi::kSpecDuckSens.def,
	                          Madoi::kSpecDuckRelease.def};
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
	    make (Madoi::tr (L"短い響き(スラップバック)", L"Slapback"), 110.0, 0, 120, 10.0, -14.0, 0, 40.0, 300.0, 5000.0, 6.0, 0.0),
	    make (Madoi::tr (L"バラード(付点 8 分)", L"Ballad (dotted 1/8)"), 350.0, 4, 80, 40.0, -12.0, 0, 70.0, 250.0, 6000.0, 10.0, 10.0),
	    make (Madoi::tr (L"ピンポン(8 分)", L"Ping-pong (1/8)"), 350.0, 6, 120, 45.0, -12.0, 1, 80.0, 300.0, 5500.0, 10.0, 0.0),
	    make (Madoi::tr (L"広い空間(長め)", L"Wide space (long)"), 520.0, 0, 120, 55.0, -16.0, 1, 100.0, 350.0, 4500.0, 12.0, 15.0),
	    make (Madoi::tr (L"テープ風", L"Tape style"), 300.0, 0, 120, 45.0, -12.0, 0, 50.0, 400.0, 3500.0, 8.0, 40.0),
	    make (Madoi::tr (L"話し声に薄く", L"Subtle on speech"), 180.0, 0, 120, 15.0, -22.0, 0, 50.0, 400.0, 5000.0, 15.0, 0.0),
	};
	return presets;
}

std::wstring userPresetDir (bool create)
{
	PWSTR base = nullptr;
	std::wstring dir;
	if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_RoamingAppData, 0, nullptr, &base)))
		dir = std::wstring (base) + L"\\MadoiProject\\MadoiDelay\\Presets";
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
	HANDLE h = FindFirstFileW ((dir + L"\\*.mdly").c_str (), &fd);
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

// 形式: 1 行目 "MadoiDelay preset 2"、以降 "p<ID>=<値>"(UTF-8 / ASCII)
//  版 1 のファイルは p11 が「ダッキング(dB)」なので、読むときに量(%)へ直す
bool savePresetFile (const std::wstring& path, const Preset& p)
{
	FILE* fp = _wfopen (path.c_str (), L"wb");
	if (!fp)
		return false;
	fprintf (fp, "MadoiDelay preset 2\r\n");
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
	int fileVersion = 1;
	p = defaultPreset ();
	p.values[kParamDuckAmount - kFirstSavedParam] = 0.0; // 版 1 のファイルに p11 が無いとき
	while (fgets (line, sizeof (line), fp))
	{
		if (!header)
		{
			header = std::strncmp (line, "MadoiDelay preset", 17) == 0;
			if (!header)
				break;
			if (std::sscanf (line + 17, "%d", &fileVersion) != 1)
				fileVersion = 1;
			continue;
		}
		int id = 0;
		double v = 0.0;
		if (std::sscanf (line, "p%d=%lf", &id, &v) == 2 && id >= static_cast<int> (kFirstSavedParam) && id < kNumParams)
		{
			if (fileVersion < 2 && id == kParamDuckAmount)
				v = duckDbToAmount (v);
			p.values[id - kFirstSavedParam] =
			    specOf (static_cast<Steinberg::Vst::ParamID> (id)).clamp (v);
		}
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

} // namespace Delay
