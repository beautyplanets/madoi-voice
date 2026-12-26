// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "util.h"

#include <shlobj.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <cwctype>

namespace Madoi {

HINSTANCE moduleInstance ()
{
	HMODULE hm = nullptr;
	GetModuleHandleExW (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
	                        GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                    reinterpret_cast<LPCWSTR> (&moduleInstance), &hm);
	return hm;
}

void copyFilesFromOldFolder (const std::wstring& oldDir, const std::wstring& newDir, const wchar_t* pattern)
{
	if (GetFileAttributesW (newDir.c_str ()) != INVALID_FILE_ATTRIBUTES)
		return;
	WIN32_FIND_DATAW fd;
	HANDLE h = FindFirstFileW ((oldDir + L"\\" + pattern).c_str (), &fd);
	if (h == INVALID_HANDLE_VALUE)
		return;
	SHCreateDirectoryExW (nullptr, newDir.c_str (), nullptr);
	do
	{
		if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
			CopyFileW ((oldDir + L"\\" + fd.cFileName).c_str (), (newDir + L"\\" + fd.cFileName).c_str (), TRUE);
	} while (FindNextFileW (h, &fd));
	FindClose (h);
}

void formatFreq (wchar_t* buf, size_t size, double hz)
{
	if (hz < 1000.0)
		swprintf (buf, size, L"%.0f Hz", hz);
	else if (hz < 10000.0)
		swprintf (buf, size, L"%.2f kHz", hz / 1000.0);
	else
		swprintf (buf, size, L"%.1f kHz", hz / 1000.0);
}

void formatNote (wchar_t* buf, size_t size, double hz, bool longCents)
{
	static const wchar_t* const names[12] = {L"C",  L"C#", L"D",  L"D#", L"E",  L"F",
	                                         L"F#", L"G",  L"G#", L"A",  L"A#", L"B"};
	const double midi = 69.0 + 12.0 * std::log2 (hz / 440.0);
	const int note = static_cast<int> (std::lround (midi));
	const int cents = static_cast<int> (std::lround ((midi - note) * 100.0));
	const int noteIndex = ((note % 12) + 12) % 12;
	const int octave = (note >= 0 ? note / 12 : (note - 11) / 12) - 1;
	swprintf (buf, size, longCents ? L"%ls%d   %+d cents" : L"%ls%d %+d¢", names[noteIndex],
	          octave, cents);
}

bool parseFrequency (const wchar_t* text, double minHz, double maxHz, double& hz)
{
	while (*text == L' ' || *text == L'\t')
		++text;
	if (!*text)
		return false;
	const wchar_t c = static_cast<wchar_t> (towupper (*text));
	if (c >= L'A' && c <= L'G')
	{
		static const int base[7] = {9, 11, 0, 2, 4, 5, 7}; // A B C D E F G
		int semis = base[c - L'A'];
		const wchar_t* p = text + 1;
		if (*p == L'#' || *p == 0x266F)
		{
			++semis;
			++p;
		}
		else if (*p == L'b' || *p == 0x266D)
		{
			--semis;
			++p;
		}
		wchar_t* end = nullptr;
		const long octave = std::wcstol (p, &end, 10);
		if (end == p)
			return false;
		const double midi = (octave + 1) * 12.0 + semis;
		hz = 440.0 * std::pow (2.0, (midi - 69.0) / 12.0);
	}
	else
	{
		wchar_t* end = nullptr;
		double v = std::wcstod (text, &end);
		if (end == text)
			return false;
		while (*end == L' ')
			++end;
		if (*end == L'k' || *end == L'K')
			v *= 1000.0;
		hz = v;
	}
	return hz >= minHz && hz <= maxHz;
}

bool parseNumber (const wchar_t* text, double minV, double maxV, double& v)
{
	wchar_t* end = nullptr;
	const double x = std::wcstod (text, &end);
	if (end == text || !std::isfinite (x))
		return false;
	v = std::max (minV, std::min (maxV, x));
	return true;
}

} // namespace Madoi
