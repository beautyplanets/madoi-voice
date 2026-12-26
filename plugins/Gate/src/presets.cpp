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

namespace Gate {

namespace {
constexpr int kCount = kNumParams - kFirstSavedParam;

// しきい値, ヒステリシス, レンジ, アタック, ホールド, リリース, キーの低域カット, キーの高域カット, ダッキングか, 外部キーか
Preset make (const wchar_t* name, double thr, double hyst, double range, double atk, double hold, double rel,
             double hpf, double lpf, bool duck = false, bool external = false)
{
	Preset p;
	p.name = name;
	const double v[kCount] = {thr, hyst, range, atk, hold, rel, hpf, lpf, duck ? 1.0 : 0.0, external ? 1.0 : 0.0, 0.0};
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
	    // 声(ゲート)。キーの低域カットで、机の振動やエアコンの低い音に反応しにくく
	    make (Madoi::tr (L"部屋ノイズを軽く下げる", L"Light room-noise reduction"), -50.0, 6.0, 12.0, 2.0, 150.0, 250.0, 100.0, 20000.0),
	    make (Madoi::tr (L"しっかりゲート", L"Tight gate"), -42.0, 6.0, 40.0, 0.5, 100.0, 150.0, 100.0, 8000.0),
	    make (Madoi::tr (L"キーボード・マウスの音対策", L"Keyboard / mouse noise"), -38.0, 8.0, 20.0, 1.0, 200.0, 200.0, 150.0, 4000.0),
	    // ダッキング(外部キー: サイドチェーンに声を入れ、BGM などにかける)
	    make (Madoi::tr (L"声で BGM を軽く下げる", L"Duck BGM with voice (light)"), -40.0, 6.0, 5.0, 40.0, 400.0, 700.0, 100.0, 8000.0, true, true),
	    make (Madoi::tr (L"声で BGM を下げる", L"Duck BGM with voice"), -40.0, 6.0, 8.0, 30.0, 400.0, 800.0, 100.0, 8000.0, true, true),
	    make (Madoi::tr (L"声で BGM を大きく下げる", L"Duck BGM with voice (heavy)"), -40.0, 6.0, 20.0, 20.0, 500.0, 1000.0, 100.0, 8000.0, true, true),
	};
	return presets;
}

std::wstring userPresetDir (bool create)
{
	PWSTR base = nullptr;
	std::wstring dir;
	if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_RoamingAppData, 0, nullptr, &base)))
		dir = std::wstring (base) + L"\\MadoiProject\\MadoiGate\\Presets";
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
	HANDLE h = FindFirstFileW ((dir + L"\\*.mgat").c_str (), &fd);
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

// 形式: 1 行目 "MadoiGate preset 1"、以降 "p<ID>=<値>"(UTF-8 / ASCII)
bool savePresetFile (const std::wstring& path, const Preset& p)
{
	FILE* fp = _wfopen (path.c_str (), L"wb");
	if (!fp)
		return false;
	fprintf (fp, "MadoiGate preset 1\r\n");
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
			header = std::strncmp (line, "MadoiGate preset", 16) == 0;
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

} // namespace Gate
