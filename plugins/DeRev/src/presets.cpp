// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "presets.h"
#include "lang.h"
#include "util.h"

#include <windows.h>
#include <shlobj.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace DeRev {

namespace {
constexpr int kCount = kNumParams - kFirstSavedParam;

// Tail %, Box %, 分析窓 ms, 敏感さ %(残響時間・箱鳴りの中心は初期値で入れるが、読み込んでも使わない)
Preset make (const wchar_t* name, double tail, double box, double window, double sens)
{
	Preset p;
	p.name = name;
	const double v[kCount] = {tail, box, window, kSpecRoom.def, kSpecBoxFreq.def, 0.0, sens};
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
	    make (Madoi::tr (L"控えめ(響きの少ない部屋)", L"Light (dry room)"), 35.0, 20.0, 20.0, 40.0),
	    make (Madoi::tr (L"標準(歌収録・歌枠)", L"Standard (singing / live)"), 50.0, 30.0, 20.0, 50.0),
	    make (Madoi::tr (L"強め(反響の強い部屋、収録向け)", L"Strong (live room, recording)"), 75.0, 50.0, 40.0, 65.0),
	    make (Madoi::tr (L"話し声(配信、遅延少なめ)", L"Talk (streaming, low latency)"), 50.0, 30.0, 5.0, 50.0),
	};
	return presets;
}

std::wstring userPresetDir (bool create)
{
	PWSTR base = nullptr;
	std::wstring dir;
	if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_RoamingAppData, 0, nullptr, &base)))
	{
		dir = std::wstring (base) + L"\\MadoiProject\\MadoiDeRev\\Presets";
		// 旧名(MadoiDeRoom)のときに保存したプリセットを引き継ぐ
		Madoi::copyFilesFromOldFolder (std::wstring (base) + L"\\MadoiProject\\MadoiDeRoom\\Presets", dir, L"*.mdrm");
	}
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
	HANDLE h = FindFirstFileW ((dir + L"\\*.mdrm").c_str (), &fd);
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

// 形式: 1 行目 "MadoiDeRev preset 1"、以降 "p<ID>=<値>"(UTF-8 / ASCII)
bool savePresetFile (const std::wstring& path, const Preset& p)
{
	FILE* fp = _wfopen (path.c_str (), L"wb");
	if (!fp)
		return false;
	fprintf (fp, "MadoiDeRev preset 1\r\n");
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
			// 旧名(MadoiDeRoom)で保存したファイルも読む
			header = std::strncmp (line, "MadoiDeRev preset", 17) == 0 || std::strncmp (line, "MadoiDeRoom preset", 18) == 0;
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

} // namespace DeRev
