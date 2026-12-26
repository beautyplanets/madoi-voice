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

namespace Harmony {

namespace {
constexpr int kCount = kNumParams - kFirstSavedParam;

// キー, スケール, ハモり 1(音程, dB, 左右), ハモり 2(音程, dB, 左右), 元の声 dB, フォルマント %, 人間らしさ %, Window ms
// (キーと Key Source はプリセットでは変えない。controller.cpp の applyPreset)
Preset make (const wchar_t* name, int key, int scale, int v1, double l1, double p1, int v2, double l2, double p2,
             double dry = 0.0, double formant = 0.0, double human = 30.0, double windowMs = kSpecWindow.def)
{
	Preset p;
	p.name = name;
	const double v[kCount] = {static_cast<double> (key), static_cast<double> (scale), static_cast<double> (v1), l1, p1,
	                          static_cast<double> (v2), l2, p2, dry, formant, human, kSpecSens.def, windowMs,
	                          static_cast<double> (kKeyManual)};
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
	    // 仕様書 v0.1 の 4 つ(大きさ % を dB に直した値: 40% = -8.0、60% = -4.4、45% = -6.9、80% = -1.9、65% = -3.7)
	    make (Madoi::tr (L"軽く(3 度上を添える)", L"Light (3rd above)"), 0, kScaleMajor, kThirdUp, -8.0, -30.0, kIntervalOff, -6.9, 40.0),
	    make (Madoi::tr (L"標準(3 度上 + 5 度上)", L"Standard (3rd + 5th above)"), 0, kScaleMajor, kThirdUp, -4.4, -40.0, kFifthUp, -6.9, 40.0),
	    make (Madoi::tr (L"強め(ハモりを前に出す)", L"Strong (harmony forward)"), 0, kScaleMajor, kThirdUp, -1.9, -40.0, kFifthUp, -3.7, 40.0,
	          0.0, 0.0, 30.0, 40.0),
	    make (Madoi::tr (L"下のハモり(3 度下)", L"Below (3rd below)"), 0, kScaleMajor, kThirdDown, -4.4, 30.0, kIntervalOff, -6.9, 40.0),
	    // 前の版からある組み込みプリセット
	    make (Madoi::tr (L"3 度上のハモり", L"3rd above"), 0, kScaleMajor, kThirdUp, -3.0, -30.0, kIntervalOff, -3.0, 40.0),
	    make (Madoi::tr (L"3 度下のハモり", L"3rd below"), 0, kScaleMajor, kThirdDown, -3.0, 30.0, kIntervalOff, -3.0, 40.0),
	    make (Madoi::tr (L"3 度上 + 5 度上(3 声)", L"3rd + 5th above (3 voices)"), 0, kScaleMajor, kThirdUp, -4.0, -50.0, kFifthUp, -6.0, 50.0),
	    make (Madoi::tr (L"3 度上 + 3 度下", L"3rd above + 3rd below"), 0, kScaleMajor, kThirdUp, -4.0, -50.0, kThirdDown, -5.0, 50.0),
	    make (Madoi::tr (L"オクターブで厚く", L"Octaves for thickness"), 0, kScaleChromatic, kOctaveUp, -12.0, -20.0, kOctaveDown, -10.0, 20.0),
	    make (Madoi::tr (L"パワーコード風(5 度下)", L"Power chord (5th below)"), 0, kScaleChromatic, kFifthDown, -6.0, 0.0, kOctaveDown, -12.0, 0.0),
	    make (Madoi::tr (L"ハモりだけ(元の声なし)", L"Harmony only (no dry)"), 0, kScaleMajor, kThirdUp, 0.0, 0.0, kIntervalOff, -3.0, 0.0, -60.0),
	};
	return presets;
}

std::wstring userPresetDir (bool create)
{
	PWSTR base = nullptr;
	std::wstring dir;
	if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_RoamingAppData, 0, nullptr, &base)))
		dir = std::wstring (base) + L"\\MadoiProject\\MadoiHarmony\\Presets";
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
	HANDLE h = FindFirstFileW ((dir + L"\\*.mhar").c_str (), &fd);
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

// 形式: 1 行目 "MadoiHarmony preset 1"、以降 "p<ID>=<値>"(UTF-8 / ASCII)
bool savePresetFile (const std::wstring& path, const Preset& p)
{
	FILE* fp = _wfopen (path.c_str (), L"wb");
	if (!fp)
		return false;
	fprintf (fp, "MadoiHarmony preset 1\r\n");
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
			header = std::strncmp (line, "MadoiHarmony preset", 19) == 0;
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

} // namespace Harmony
