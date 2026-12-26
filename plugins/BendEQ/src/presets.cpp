// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "presets.h"

#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <sstream>
#include "lang.h"
#include "util.h"

namespace BendEQ {

namespace {

Band peak (double hz, double q, double db)
{
	return {BandType::Peak, hz, db, q, 12};
}
Band lowShelf (double hz, double q, double db)
{
	return {BandType::LowShelf, hz, db, q, 12};
}
Band highShelf (double hz, double q, double db)
{
	return {BandType::HighShelf, hz, db, q, 12};
}
Band highPass (double hz, int slope)
{
	return {BandType::HighPass, hz, 0.0, 1.0, slope};
}
Band lowPass (double hz, int slope)
{
	return {BandType::LowPass, hz, 0.0, 1.0, slope};
}

Preset make (const wchar_t* name, std::initializer_list<Band> bands)
{
	Preset p;
	p.name = name;
	for (const Band& b : bands)
		p.curve.addBand (b);
	return p;
}

const char* typeKey (BandType t)
{
	switch (t)
	{
		case BandType::Peak: return "peak";
		case BandType::LowShelf: return "lowshelf";
		case BandType::HighShelf: return "highshelf";
		case BandType::HighPass: return "highpass";
		case BandType::LowPass: return "lowpass";
	}
	return "peak";
}

bool typeFromKey (const std::string& key, BandType& t)
{
	static const struct
	{
		const char* key;
		BandType type;
	} table[] = {{"peak", BandType::Peak},         {"lowshelf", BandType::LowShelf},
	             {"highshelf", BandType::HighShelf}, {"highpass", BandType::HighPass},
	             {"lowpass", BandType::LowPass}};
	for (const auto& e : table)
	{
		if (key == e.key)
		{
			t = e.type;
			return true;
		}
	}
	return false;
}

} // namespace

// ボーカル向けの設定例(パラメトリック EQ の値をそのままバンドにしたもの)
const std::vector<Preset>& builtinPresets ()
{
	static const std::vector<Preset> presets = {
	    make (Madoi::tr (L"ボーカル: 高域を派手に", L"Vocal: bright highs"), {peak (447, 1.86, -1.2), peak (8370, 2.4, 3.7)}),
	    make (Madoi::tr (L"ボーカル: 肉声感を出す", L"Vocal: more natural body"), {lowShelf (242, 1.0, 2.5), highShelf (9730, 1.0, 3.2)}),
	    make (Madoi::tr (L"男性ボーカル: 前に出す", L"Male vocal: bring forward"),
	          {peak (200, 0.32, -0.7), peak (2000, 1.41, 2.2), peak (6380, 0.98, 3.4)}),
	    make (Madoi::tr (L"男性ボーカル: すっきり", L"Male vocal: clean"),
	          {peak (167.6, 0.32, 2.0), peak (273, 4.27, -7.4), peak (2410, 2.88, 2.9),
	           highShelf (6730, 0.98, 2.2)}),
	    make (Madoi::tr (L"男性ボーカル: 太く", L"Male vocal: thicker"),
	          {lowShelf (131.4, 1.0, -2.0), peak (235.8, 1.7, 3.0), peak (465, 1.62, -1.6),
	           highShelf (16190, 1.02, 3.2)}),
	    make (Madoi::tr (L"女性ボーカル: すっきり", L"Female vocal: clean"),
	          {peak (121.3, 0.54, -1.4), peak (406.4, 0.85, 1.3), peak (2620, 2.18, 2.3),
	           peak (6370, 1.41, 2.2)}),
	    make (Madoi::tr (L"女性ボーカル: 存在感", L"Female vocal: presence"),
	          {lowShelf (104.9, 1.0, -7.8), peak (315.7, 0.89, 1.5), peak (2240, 0.71, 3.5),
	           peak (6220, 1.0, 2.9)}),
	    make (Madoi::tr (L"女性ボーカル: やわらかく", L"Female vocal: softer"),
	          {lowShelf (69.1, 1.0, -4.2), peak (275.2, 1.44, 4.1), peak (2450, 0.76, 1.7),
	           highShelf (8400, 1.0, 3.6)}),
	    make (Madoi::tr (L"ナレーション: 聴き取りやすく", L"Narration: clearer"),
	          {highPass (80.5, 18), peak (685, 5.26, -8.6), peak (2820, 0.46, 2.2)}),
	    make (Madoi::tr (L"ラップ: 歯切れよく", L"Rap: punchy"),
	          {highPass (120.3, 12), peak (734, 2.81, -2.9), lowPass (15100, 18)}),
	    make (Madoi::tr (L"効果: ささやき声", L"Effect: whisper"), {highPass (456, 12), peak (3650, 1.78, -3.9)}),
	    make (Madoi::tr (L"効果: ラジオ風", L"Effect: radio"), {highPass (1010, 18), lowPass (3950, 18)}),
	    make (Madoi::tr (L"効果: 古いマイク風", L"Effect: old microphone"),
	          {peak (421.6, 0.93, -3.0), peak (1020, 1.23, -2.5), peak (5030, 2.14, -4.8),
	           peak (9590, 1.0, -4.3)}),
	};
	return presets;
}

std::string presetToText (const Curve& curve)
{
	std::string out = "# MadoiBendEQ preset v1\n";
	char line[160];
	for (int i = 0; i < curve.size (); ++i)
	{
		std::snprintf (line, sizeof (line), "point %.6g %.4g\n", curve.point (i).hz, curve.point (i).db);
		out += line;
	}
	for (int i = 0; i < curve.bandCount (); ++i)
	{
		const Band& b = curve.band (i);
		std::snprintf (line, sizeof (line), "band %s %.6g %.4g %.4g %d\n", typeKey (b.type), b.hz,
		               b.db, b.q, b.slope);
		out += line;
	}
	return out;
}

bool presetFromText (const std::string& text, Curve& curve)
{
	std::vector<double> data;
	std::vector<double> pts;
	std::vector<double> bands;
	std::istringstream in (text);
	std::string line;
	while (std::getline (in, line))
	{
		if (!line.empty () && line.back () == '\r')
			line.pop_back ();
		if (line.size () >= 3 && static_cast<unsigned char> (line[0]) == 0xEF) // BOM
			line.erase (0, 3);
		std::istringstream ls (line);
		std::string kind;
		if (!(ls >> kind) || kind[0] == '#')
			continue;
		if (kind == "point")
		{
			double hz = 0, db = 0;
			if (!(ls >> hz >> db))
				return false;
			pts.push_back (hz);
			pts.push_back (db);
		}
		else if (kind == "band")
		{
			std::string key;
			double hz = 0, db = 0, q = 1;
			int slope = 12;
			BandType t;
			if (!(ls >> key >> hz) || !typeFromKey (key, t))
				return false;
			ls >> db >> q >> slope; // 省略されていたら既定値のまま
			bands.push_back (static_cast<double> (static_cast<int> (t)));
			bands.push_back (hz);
			bands.push_back (db);
			bands.push_back (q);
			bands.push_back (slope);
		}
		else
		{
			return false;
		}
	}
	if (pts.empty ())
	{
		// 点の指定が無ければ平ら(両端だけ)
		pts = {Curve::kMinHz, 0.0, Curve::kMaxHz, 0.0};
	}
	data.push_back (-1.0);
	data.push_back (static_cast<double> (pts.size () / 2));
	data.insert (data.end (), pts.begin (), pts.end ());
	data.push_back (static_cast<double> (bands.size () / 5));
	data.insert (data.end (), bands.begin (), bands.end ());
	return curve.deserialize (data.data (), data.size ());
}

std::wstring presetFolder ()
{
	wchar_t appdata[MAX_PATH] = L"";
	if (GetEnvironmentVariableW (L"APPDATA", appdata, MAX_PATH) == 0)
		return L".";
	std::wstring path = appdata;
	// 旧名(SplineEQ)のときに保存したプリセットを引き継ぐ
	Madoi::copyFilesFromOldFolder (path + L"\\MadoiProject\\SplineEQ\\Presets", path + L"\\MadoiProject\\MadoiBendEQ\\Presets",
	                               L"*.speq");
	for (const wchar_t* part : {L"\\MadoiProject", L"\\MadoiBendEQ", L"\\Presets"})
	{
		path += part;
		CreateDirectoryW (path.c_str (), nullptr); // 既にあれば何もしない
	}
	return path;
}

std::vector<std::wstring> listUserPresets ()
{
	std::vector<std::wstring> files;
	const std::wstring folder = presetFolder ();
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW ((folder + L"\\*.speq").c_str (), &fd);
	if (h == INVALID_HANDLE_VALUE)
		return files;
	do
	{
		if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
			files.push_back (folder + L"\\" + fd.cFileName);
	} while (FindNextFileW (h, &fd));
	FindClose (h);
	std::sort (files.begin (), files.end ());
	return files;
}

std::wstring presetDisplayName (const std::wstring& path)
{
	size_t slash = path.find_last_of (L"\\/");
	std::wstring name = (slash == std::wstring::npos) ? path : path.substr (slash + 1);
	const size_t dot = name.find_last_of (L'.');
	if (dot != std::wstring::npos)
		name.erase (dot);
	return name;
}

bool savePresetFile (const std::wstring& path, const Curve& curve)
{
	FILE* f = _wfopen (path.c_str (), L"wb");
	if (!f)
		return false;
	const std::string text = presetToText (curve);
	const bool ok = std::fwrite (text.data (), 1, text.size (), f) == text.size ();
	std::fclose (f);
	return ok;
}

bool loadPresetFile (const std::wstring& path, Curve& curve)
{
	FILE* f = _wfopen (path.c_str (), L"rb");
	if (!f)
		return false;
	std::string text;
	char buf[4096];
	size_t n;
	while ((n = std::fread (buf, 1, sizeof (buf), f)) > 0 && text.size () < 1000000)
		text.append (buf, n);
	std::fclose (f);
	return presetFromText (text, curve);
}

} // namespace BendEQ
