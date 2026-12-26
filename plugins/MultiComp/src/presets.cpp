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

namespace MultiComp {

namespace {
constexpr int kCount = kNumParams - kFirstSavedParam;

// 1 バンド分: しきい値, 比率, アタック, リリース, RMS か, ゲイン
struct B
{
	double thr, ratio, atk, rel;
	bool rms;
	double gain;
};

// 低 / 中の境目, 中 / 高の境目, ニー, マスター, 低・中・高
Preset make (const wchar_t* name, double xlo, double xhi, double knee, double master, B lo, B mid, B hi)
{
	Preset p;
	p.name = name;
	p.values[kParamXoverLow - kFirstSavedParam] = xlo;
	p.values[kParamXoverHigh - kFirstSavedParam] = xhi;
	p.values[kParamKnee - kFirstSavedParam] = knee;
	p.values[kParamMaster - kFirstSavedParam] = master;
	const B bands[kBands] = {lo, mid, hi};
	for (int k = 0; k < kBands; ++k)
	{
		const B& b = bands[k];
		const double v[kBandStride] = {b.thr, b.ratio, b.atk, b.rel, b.rms ? 1.0 : 0.0, b.gain, 1.0, 0.0};
		for (int i = 0; i < kBandStride; ++i)
			p.values[bandParam (k, i) - kFirstSavedParam] = v[i];
	}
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
	    // 配信向け(低域のふくらみと高域の刺さりを、それぞれ軽く抑える)
	    make (Madoi::tr (L"配信トーク(帯域ごとに軽く)", L"Stream talk (light per band)"), 150.0, 5500.0, 8.0, 0.0,
	          {-32.0, 3.0, 30.0, 250.0, false, 0.0}, {-26.0, 2.5, 10.0, 150.0, true, 2.0}, {-34.0, 3.0, 3.0, 80.0, false, 0.0}),
	    // 2mix 向け(一般的な設定例を参考にした)
	    make (Madoi::tr (L"2mix ナチュラル", L"2mix natural"), 217.5, 7200.0, 6.0, 1.4,
	          {-16.0, 3.2, 148.0, 1244.0, false, -0.4}, {-22.4, 5.4, 171.0, 1196.0, true, 0.0}, {-11.2, 6.1, 99.0, 1780.0, false, -0.4}),
	    make (Madoi::tr (L"ボーカルをフィーチャー", L"Feature the vocal"), 250.5, 3700.0, 6.0, 1.0,
	          {-18.4, 3.7, 148.0, 1149.0, false, -1.4}, {-32.0, 3.6, 138.0, 593.0, true, 2.2}, {-20.0, 6.1, 138.0, 1058.0, false, 1.8}),
	    make (Madoi::tr (L"低域を強調", L"Bass emphasis"), 91.8, 6200.0, 6.0, 1.0,
	          {-31.2, 4.4, 118.0, 696.0, false, 1.4}, {-25.6, 5.4, 53.0, 769.0, true, 0.4}, {-18.4, 6.1, 86.0, 1343.0, false, 0.4}),
	};
	return presets;
}

std::wstring userPresetDir (bool create)
{
	PWSTR base = nullptr;
	std::wstring dir;
	if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_RoamingAppData, 0, nullptr, &base)))
		dir = std::wstring (base) + L"\\MadoiProject\\MadoiMultiComp\\Presets";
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
	HANDLE h = FindFirstFileW ((dir + L"\\*.mmcp").c_str (), &fd);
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

// 形式: 1 行目 "MadoiMultiComp preset 1"、以降 "p<ID>=<値>"(UTF-8 / ASCII)
bool savePresetFile (const std::wstring& path, const Preset& p)
{
	FILE* fp = _wfopen (path.c_str (), L"wb");
	if (!fp)
		return false;
	fprintf (fp, "MadoiMultiComp preset 1\r\n");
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
			header = std::strncmp (line, "MadoiMultiComp preset", 21) == 0;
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

} // namespace MultiComp
