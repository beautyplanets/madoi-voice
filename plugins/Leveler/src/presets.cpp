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

namespace Leveler {

namespace {
constexpr int kCount = kNumSaved;

// 目標, 下げる上限, 上げる上限, 感度, 速さ(ms), 音楽に寄せる(%), 音楽との差, 寄せる割合(%)
Preset make (const wchar_t* name, double target, double down, double up, double sens, double speed,
             double follow = 0.0, double offset = 6.0, double amount = 70.0)
{
	Preset p;
	p.name = name;
	const double v[kCount] = {target, down, up, sens, speed, follow, offset, amount};
	std::copy (v, v + kCount, p.values);
	return p;
}
} // namespace

Preset defaultPreset ()
{
	Preset p;
	p.name = Madoi::tr (L"初期値", L"Default");
	for (int i = 0; i < kCount; ++i)
		p.values[i] = specOf (kSavedIds[i]).def;
	return p;
}

const std::vector<Preset>& builtinPresets ()
{
	static const std::vector<Preset> presets = {
	    defaultPreset (),
	    // 標準の設定。検出の重みの分、目標は名前の値より 2dB 低い
	    make (Madoi::tr (L"標準(目標 -20)", L"Standard (target -20)"), -22.0, 6.0, 6.0, -60.0, 400.0),
	    make (Madoi::tr (L"標準(目標 -30)", L"Standard (target -30)"), -32.0, 6.0, 6.0, -60.0, 400.0),
	    make (Madoi::tr (L"配信のしゃべり", L"Streaming talk"), -22.0, 8.0, 8.0, -50.0, 400.0, 0.0, 6.0, 80.0),
	    make (Madoi::tr (L"ゆっくり控えめ", L"Slow and gentle"), -22.0, 6.0, 6.0, -50.0, 1200.0, 0.0, 6.0, 60.0),
	    make (Madoi::tr (L"速めにしっかり", L"Fast and firm"), -22.0, 12.0, 12.0, -48.0, 150.0, 0.0, 6.0, 90.0),
	    make (Madoi::tr (L"小さい声を持ち上げる", L"Lift quiet voice"), -22.0, 4.0, 12.0, -54.0, 500.0, 0.0, 6.0, 80.0),
	    make (Madoi::tr (L"大声だけ抑える", L"Tame loud voice only"), -18.0, 12.0, 0.0, -50.0, 250.0, 0.0, 6.0, 80.0),
	    make (Madoi::tr (L"ゲーム音に合わせる", L"Follow game audio"), -22.0, 8.0, 8.0, -50.0, 500.0, 60.0, 6.0, 70.0),
	};
	return presets;
}

std::wstring userPresetDir (bool create)
{
	PWSTR base = nullptr;
	std::wstring dir;
	if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_RoamingAppData, 0, nullptr, &base)))
		dir = std::wstring (base) + L"\\MadoiProject\\MadoiLeveler\\Presets";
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
	HANDLE h = FindFirstFileW ((dir + L"\\*.mlev").c_str (), &fd);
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

// 形式: 1 行目 "MadoiLeveler preset 1"、以降 "p<ID>=<値>"(UTF-8 / ASCII)
bool savePresetFile (const std::wstring& path, const Preset& p)
{
	FILE* fp = _wfopen (path.c_str (), L"wb");
	if (!fp)
		return false;
	fprintf (fp, "MadoiLeveler preset 2\r\n");
	for (int i = 0; i < kCount; ++i)
		fprintf (fp, "p%d=%.6g\r\n", static_cast<int> (kSavedIds[i]), p.values[i]);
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
			header = std::strncmp (line, "MadoiLeveler preset", 16) == 0;
			if (!header)
				break;
			continue;
		}
		int id = 0;
		double v = 0.0;
		if (std::sscanf (line, "p%d=%lf", &id, &v) == 2 && id >= 0)
		{
			const int i = savedIndex (static_cast<Steinberg::Vst::ParamID> (id));
			if (i >= 0)
				p.values[i] = specOf (static_cast<Steinberg::Vst::ParamID> (id)).clamp (v);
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

} // namespace Leveler
