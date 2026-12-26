// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "lang.h"

#include <windows.h>

#include <string>

// 名前空間の外の静的な表(プリセット名など)からも呼ばれるため、DLL の読み込み中に動くことがある。
// そのため kernel32 の関数(ファイルの読み込み、環境変数、表示言語)だけを使う。

namespace Madoi {

namespace {

enum class Lang { Unknown, Japanese, English };

Lang fromCode (const std::string& code)
{
	if (code.size () >= 2 && (code[0] == 'j' || code[0] == 'J') && (code[1] == 'a' || code[1] == 'A'))
		return Lang::Japanese;
	return code.empty () ? Lang::Unknown : Lang::English;
}

std::wstring envVar (const wchar_t* name)
{
	wchar_t buf[1024];
	const DWORD n = GetEnvironmentVariableW (name, buf, 1024);
	return (n > 0 && n < 1024) ? std::wstring (buf, n) : std::wstring ();
}

bool fileExists (const std::wstring& path)
{
	const DWORD a = GetFileAttributesW (path.c_str ());
	return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

std::string readSmallFile (const std::wstring& path)
{
	std::string text;
	HANDLE h = CreateFileW (path.c_str (), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
	                        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE)
		return text;
	LARGE_INTEGER size {};
	if (GetFileSizeEx (h, &size) && size.QuadPart > 0 && size.QuadPart < 4 * 1024 * 1024)
	{
		text.resize (static_cast<size_t> (size.QuadPart));
		DWORD got = 0;
		if (!ReadFile (h, &text[0], static_cast<DWORD> (text.size ()), &got, nullptr))
			got = 0;
		text.resize (got);
	}
	CloseHandle (h);
	return text;
}

// ini の [General] にある Language= の値(無ければ空)
std::string iniLanguage (const std::wstring& path)
{
	std::string text = readSmallFile (path);
	if (text.size () >= 3 && static_cast<unsigned char> (text[0]) == 0xEF &&
	    static_cast<unsigned char> (text[1]) == 0xBB && static_cast<unsigned char> (text[2]) == 0xBF)
		text.erase (0, 3);

	bool inGeneral = false;
	size_t pos = 0;
	while (pos < text.size ())
	{
		size_t end = text.find ('\n', pos);
		if (end == std::string::npos)
			end = text.size ();
		std::string line = text.substr (pos, end - pos);
		pos = end + 1;
		while (!line.empty () && (line.back () == '\r' || line.back () == ' ' || line.back () == '\t'))
			line.pop_back ();
		size_t s = 0;
		while (s < line.size () && (line[s] == ' ' || line[s] == '\t'))
			++s;
		line.erase (0, s);
		if (line.empty ())
			continue;
		if (line[0] == '[')
		{
			inGeneral = (line == "[General]");
			continue;
		}
		if (inGeneral && line.compare (0, 9, "Language=") == 0)
			return line.substr (9);
	}
	return std::string ();
}

std::wstring exePath ()
{
	wchar_t buf[MAX_PATH * 2] = L"";
	const DWORD n = GetModuleFileNameW (nullptr, buf, MAX_PATH * 2);
	return (n > 0 && n < MAX_PATH * 2) ? std::wstring (buf, n) : std::wstring ();
}

std::wstring parentDir (const std::wstring& path)
{
	const size_t slash = path.find_last_of (L"\\/");
	return slash == std::wstring::npos ? std::wstring () : path.substr (0, slash);
}

bool endsWithNoCase (const std::wstring& s, const wchar_t* tail)
{
	const size_t n = wcslen (tail);
	return s.size () >= n && _wcsicmp (s.c_str () + s.size () - n, tail) == 0;
}

// OBS の中で動いていれば、OBS の言語設定(未設定なら Unknown)
Lang obsLanguage ()
{
	const std::wstring exe = exePath ();
	if (!endsWithNoCase (exe, L"\\obs64.exe"))
		return Lang::Unknown;

	// ポータブル版: obs64.exe の 2 つ上(OBS のフォルダ)に portable_mode 等があるか、--portable / -p で起動
	const std::wstring base = parentDir (parentDir (parentDir (exe)));
	bool portable = false;
	for (const wchar_t* name : {L"\\portable_mode", L"\\obs_portable_mode", L"\\portable_mode.txt",
	                            L"\\obs_portable_mode.txt"})
		portable = portable || fileExists (base + name);
	const std::wstring cmd = GetCommandLineW ();
	if (cmd.find (L" --portable") != std::wstring::npos || cmd.find (L" -p") != std::wstring::npos)
		portable = true;

	std::wstring dir;
	if (portable)
		dir = base + L"\\config\\obs-studio";
	else
	{
		const std::wstring appdata = envVar (L"APPDATA");
		if (appdata.empty ())
			return Lang::Unknown;
		dir = appdata + L"\\obs-studio";
	}

	// OBS 31 以降は user.ini、それより前は global.ini
	for (const wchar_t* name : {L"\\user.ini", L"\\global.ini"})
	{
		const Lang l = fromCode (iniLanguage (dir + name));
		if (l != Lang::Unknown)
			return l;
	}
	return Lang::Unknown;
}

Lang detect ()
{
	std::wstring env = envVar (L"MADOI_UI_LANG");
	if (!env.empty ())
	{
		std::string code;
		for (wchar_t c : env)
			code.push_back (c < 0x80 ? static_cast<char> (c) : '?');
		const Lang l = fromCode (code);
		if (l != Lang::Unknown)
			return l;
	}
	const Lang obs = obsLanguage ();
	if (obs != Lang::Unknown)
		return obs;
	return PRIMARYLANGID (GetUserDefaultUILanguage ()) == LANG_JAPANESE ? Lang::Japanese : Lang::English;
}

} // namespace

bool uiJapanese ()
{
	static const bool ja = detect () == Lang::Japanese;
	return ja;
}

} // namespace Madoi
