// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
// MadoiHost: VST3 プラグインの単体テスト用ホスト
//   入力(マイク / WAV のループ / 無音)→ プラグイン → 既定の再生デバイス
//   プラグインの画面をそのままウィンドウに表示する。状態は終了時に保存して次回復元する。
#include "audioengine.h"
#include "hostlang.h"
#include "pluginhost.h"

#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"

#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <thread>
#include <cwctype>
#include <iterator>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <fstream>
#include <string>
#include <vector>

using namespace MadoiHost;
namespace fs = std::filesystem;

namespace {

enum MenuId : UINT
{
	kIdOpen = 100,
	kIdReload,
	kIdClose,
	kIdExit,
	kIdInSilence = 200,
	kIdInMic,
	kIdInWav,
	kIdInWavLast,
	kIdMute = 300,
	kIdRestartAudio,
	kIdLangEn = 400,
	kIdLangJa,
	kIdDistBase = 1000, // dist 内のプラグイン一覧
};

const wchar_t* kAppTitle = L"MadoiHost";
const UINT_PTR kTimerTitle = 1;

HWND gWnd = nullptr;
PluginInstance gPlugin;
AudioEngine gEngine;
IPlugView* gView = nullptr;
StereoClip gClip;
InputMode gMode = InputMode::Silence;
std::wstring gWavPath;
std::wstring gLastPlugin; // 閉じたあと「再読み込み」で使う
std::vector<std::wstring> gDistList;
bool gInResize = false;

//------------------------------------------------------------------------
// 設定ファイル: %APPDATA%\MadoiProject\MadoiHost\host.ini と <プラグイン名>.state
fs::path settingsDir ()
{
	PWSTR p = nullptr;
	fs::path dir;
	if (SUCCEEDED (SHGetKnownFolderPath (FOLDERID_RoamingAppData, 0, nullptr, &p)))
		dir = fs::path (p) / L"MadoiProject" / L"MadoiHost";
	CoTaskMemFree (p);
	std::error_code ec;
	fs::create_directories (dir, ec);
	return dir;
}
std::wstring iniPath () { return (settingsDir () / L"host.ini").wstring (); }
std::wstring iniGet (const wchar_t* key, const wchar_t* def = L"")
{
	wchar_t buf[2048];
	GetPrivateProfileStringW (L"Host", key, def, buf, 2048, iniPath ().c_str ());
	return buf;
}
void iniSet (const wchar_t* key, const std::wstring& v) { WritePrivateProfileStringW (L"Host", key, v.c_str (), iniPath ().c_str ()); }

fs::path statePath (const std::wstring& pluginName)
{
	std::wstring n = pluginName;
	for (auto& c : n)
		if (wcschr (L"\\/:*?\"<>|", c)) c = L'_';
	return settingsDir () / (n + L".state");
}

//------------------------------------------------------------------------
// 診断用のログ(%APPDATA%\MadoiProject\MadoiHost\host.log)。起動のたびに作り直す。
// 見張りのスレッドが、画面(UI スレッド)や音声スレッドが止まったら、そのとき何をしていたかを書く。
std::mutex gLogMutex;
std::atomic<const wchar_t*> gStep {L""};          // UI スレッドがいま何をしているか
std::atomic<int> gInProcess {0};                  // 音声スレッドがプラグインの process 中か
std::atomic<unsigned long long> gCallbacks {0};   // 音声コールバックの回数
std::atomic<bool> gQuitWatch {false};

void hlog (const wchar_t* fmt, ...)
{
	wchar_t msg[1024];
	va_list ap;
	va_start (ap, fmt);
	vswprintf (msg, 1024, fmt, ap);
	va_end (ap);
	SYSTEMTIME t;
	GetLocalTime (&t);
	wchar_t line[1200];
	swprintf (line, 1200, L"%02d:%02d:%02d.%03d  %ls\r\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, msg);
	char utf8[4000];
	int n = WideCharToMultiByte (CP_UTF8, 0, line, -1, utf8, sizeof (utf8), nullptr, nullptr);
	if (n <= 1)
		return;
	std::lock_guard<std::mutex> lock (gLogMutex);
	FILE* fp = _wfopen ((settingsDir () / L"host.log").c_str (), L"ab");
	if (fp)
	{
		fwrite (utf8, 1, static_cast<size_t> (n - 1), fp);
		fclose (fp);
	}
}

void step (const wchar_t* s)
{
	gStep = s;
	hlog (L"[UI] %ls", s);
}

void watchdog ()
{
	bool uiHung = false, audioHung = false;
	unsigned long long lastCb = gCallbacks.load ();
	int quietSec = 0;
	while (!gQuitWatch)
	{
		std::this_thread::sleep_for (std::chrono::seconds (1));
		if (gQuitWatch || !gWnd)
			break;
		DWORD_PTR r = 0;
		const bool ok = SendMessageTimeoutW (gWnd, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 2000, &r) != 0;
		if (!ok && !uiHung)
			hlog (tr (L"!!! 画面が応答しません。そのときの処理: %ls", L"!!! The window is not responding. Current step: %ls"), gStep.load ());
		if (ok && uiHung)
			hlog (tr (L"画面が応答するようになりました", L"The window is responding again"));
		uiHung = !ok;

		const unsigned long long cb = gCallbacks.load ();
		quietSec = cb == lastCb ? quietSec + 1 : 0;
		lastCb = cb;
		const bool stuck = gInProcess.load () != 0 && quietSec >= 2;
		if (stuck && !audioHung)
			hlog (tr (L"!!! 音声スレッドがプラグインの process から戻りません", L"!!! The audio thread has not returned from the plug-in's process call"));
		audioHung = stuck;
	}
}

void saveSettings ()
{
	iniSet (L"Plugin", gLastPlugin);
	iniSet (L"Input", std::to_wstring (static_cast<int> (gMode)));
	iniSet (L"Wav", gWavPath);
	iniSet (L"Mute", gEngine.muteOutput ? L"1" : L"0");
	if (gWnd && !IsIconic (gWnd) && !IsZoomed (gWnd))
	{
		RECT r;
		GetWindowRect (gWnd, &r);
		iniSet (L"X", std::to_wstring (r.left));
		iniSet (L"Y", std::to_wstring (r.top));
	}
}

void savePluginState ()
{
	if (!gPlugin.loaded ()) return;
	std::vector<char> s = gPlugin.saveState ();
	if (s.empty ()) return;
	std::ofstream f (statePath (gPlugin.name ()), std::ios::binary);
	f.write (s.data (), static_cast<std::streamsize> (s.size ()));
}

void loadPluginState ()
{
	std::ifstream f (statePath (gPlugin.name ()), std::ios::binary);
	if (!f)
	{
		// 改名したプラグインは、旧名で保存した状態を読む
		static const wchar_t* const kRenamed[][2] = {
		    {L"MadoiBendEQ", L"SplineEQ"}, {L"MadoiAutoAdapt", L"MadoiAutoKey"}, {L"MadoiDeRev", L"MadoiDeRoom"}};
		for (auto& r : kRenamed)
			if (gPlugin.name () == r[0])
				f.open (statePath (r[1]), std::ios::binary);
		if (!f.is_open ()) return;
		f.clear ();
	}
	std::vector<char> s ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char> ());
	gPlugin.loadState (s);
}

//------------------------------------------------------------------------
// リポジトリの dist\Release, dist\Debug にある .vst3 を集める(exe の場所から上へたどる)
void scanDist ()
{
	gDistList.clear ();
	wchar_t exe[MAX_PATH];
	GetModuleFileNameW (nullptr, exe, MAX_PATH);
	std::error_code ec;
	for (fs::path p = fs::path (exe).parent_path (); !p.empty () && p != p.root_path (); p = p.parent_path ())
	{
		if (!fs::exists (p / L"MadoiVoice.sln", ec)) continue;
		for (const wchar_t* cfg : {L"Release", L"Debug"})
		{
			fs::path d = p / L"dist" / cfg;
			if (!fs::is_directory (d, ec)) continue;
			for (auto& e : fs::directory_iterator (d, ec))
				if (e.is_directory () && e.path ().extension () == L".vst3") gDistList.push_back (e.path ().wstring ());
		}
		break;
	}
}

//------------------------------------------------------------------------
void message (const std::wstring& text, UINT icon = MB_ICONWARNING)
{
	MessageBoxW (gWnd, text.c_str (), kAppTitle, MB_OK | icon);
}

void updateTitle ()
{
	std::wstring t = kAppTitle;
	if (gPlugin.loaded ()) t = gPlugin.name () + L" - " + t;
	wchar_t buf[256];
	const wchar_t* in = gMode == InputMode::Mic ? tr (L"マイク", L"Microphone") : gMode == InputMode::Wav ? L"WAV" : tr (L"無音", L"Silence");
	swprintf (buf, 256, tr (L"  |  %.0f Hz / %d  |  遅延 %d  |  DSP %.1f%%  |  入力: %s%s", L"  |  %.0f Hz / %d  |  Latency %d  |  DSP %.1f%%  |  Input: %s%s"), gEngine.sampleRate (),
	          gEngine.maxBlock (), gPlugin.loaded () ? gPlugin.latency () : 0, gEngine.cpuLoad () * 100.0f, in,
	          gEngine.muteOutput ? tr (L"  [出力ミュート]", L"  [Output muted]") : L"");
	if (gEngine.isOpen ()) t += buf;
	SetWindowTextW (gWnd, t.c_str ());
}

//------------------------------------------------------------------------
void startAudio ()
{
	if (!gEngine.isOpen ()) return;
	std::wstring err;
	auto cb = [] (float* const* in, float* const* out, int n) {
		++gCallbacks;
		if (gPlugin.started ())
		{
			gInProcess = 1;
			gPlugin.process (in, out, n);
			gInProcess = 0;
		}
		else
		{
			std::copy (in[0], in[0] + n, out[0]);
			std::copy (in[1], in[1] + n, out[1]);
		}
	};
	step (tr (L"音声の開始", L"Start audio"));
	if (!gEngine.start (gMode, &gClip, cb, err))
	{
		hlog (tr (L"音声を開始できません: %ls", L"Cannot start audio: %ls"), err.c_str ());
		message (err);
		if (gMode != InputMode::Silence)
		{
			gMode = InputMode::Silence;
			gEngine.start (gMode, &gClip, cb, err);
		}
	}
}

void setClientSize (int w, int h)
{
	RECT r {0, 0, w, h};
	DWORD style = static_cast<DWORD> (GetWindowLongPtrW (gWnd, GWL_STYLE));
	DWORD ex = static_cast<DWORD> (GetWindowLongPtrW (gWnd, GWL_EXSTYLE));
	AdjustWindowRectExForDpi (&r, style, TRUE, ex, GetDpiForWindow (gWnd));
	gInResize = true;
	SetWindowPos (gWnd, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
	gInResize = false;
}

void applyContentScale ()
{
	if (!gView) return;
	void* obj = nullptr;
	if (gView->queryInterface (IPlugViewContentScaleSupport::iid, &obj) == kResultOk && obj)
	{
		auto* cs = static_cast<IPlugViewContentScaleSupport*> (obj);
		cs->setContentScaleFactor (GetDpiForWindow (gWnd) / 96.0f);
		cs->release ();
	}
}

void closeView ()
{
	if (!gView) return;
	step (tr (L"プラグイン画面を閉じる", L"Close the plug-in window"));
	gView->removed ();
	gView->setFrame (nullptr);
	gView->release ();
	gView = nullptr;
	InvalidateRect (gWnd, nullptr, TRUE);
}

void openView ()
{
	closeView ();
	if (!gPlugin.controller ()) return;
	step (tr (L"プラグイン画面を作る (createView)", L"Create the plug-in window (createView)"));
	gView = gPlugin.controller ()->createView (ViewType::kEditor);
	if (!gView) return;
	if (gView->isPlatformTypeSupported (kPlatformTypeHWND) != kResultTrue)
	{
		gView->release ();
		gView = nullptr;
		return;
	}
	gView->setFrame (&gPlugin.frame ());
	applyContentScale ();
	ViewRect vr;
	if (gView->getSize (&vr) == kResultOk && vr.getWidth () > 0 && vr.getHeight () > 0)
		setClientSize (vr.getWidth (), vr.getHeight ());
	step (tr (L"プラグイン画面を貼り付ける (attached)", L"Attach the plug-in window (attached)"));
	if (gView->attached (gWnd, kPlatformTypeHWND) != kResultOk)
	{
		gView->setFrame (nullptr);
		gView->release ();
		gView = nullptr;
		message (tr (L"プラグインの画面を開けませんでした", L"Could not open the plug-in window"));
		return;
	}
	if (gView->getSize (&vr) == kResultOk) gView->onSize (&vr);
	step (tr (L"プラグイン画面を開いた", L"The plug-in window is open"));
}

void closePlugin ()
{
	gEngine.stop ();
	savePluginState ();
	closeView ();
	gPlugin.unload ();
	startAudio ();
	updateTitle ();
}

void openPlugin (const std::wstring& path)
{
	step (tr (L"音声の停止", L"Stop audio"));
	gEngine.stop ();
	step (tr (L"状態の保存 (getState)", L"Save the state (getState)"));
	savePluginState ();
	closeView ();
	std::wstring err;
	hlog (tr (L"プラグインを開く: %ls", L"Open plug-in: %ls"), path.c_str ());
	iniSet (L"Opening", path); // 開き終わったら消す。残っていたら、前回はここで固まった(落ちた)
	step (tr (L"プラグインの読み込み (load)", L"Load the plug-in (load)"));
	if (!gPlugin.load (path, err))
	{
		hlog (tr (L"読み込み失敗: %ls", L"Load failed: %ls"), err.c_str ());
		iniSet (L"Opening", L"");
		message (err);
		startAudio ();
		updateTitle ();
		return;
	}
	gLastPlugin = path;
	step (tr (L"保存した状態の読み込み (setState)", L"Restore the saved state (setState)"));
	loadPluginState ();
	step (tr (L"処理の開始 (setupProcessing / setActive)", L"Start processing (setupProcessing / setActive)"));
	if (gEngine.isOpen () && !gPlugin.start (gEngine.sampleRate (), gEngine.maxBlock (), err)) message (err);
	openView ();
	startAudio ();
	saveSettings ();
	updateTitle ();
	iniSet (L"Opening", L"");
	step (tr (L"待機中", L"Idle"));
}

bool loadClip (const std::wstring& path)
{
	std::wstring err;
	StereoClip c;
	if (!loadWav (path, gEngine.sampleRate (), c, err))
	{
		message (err);
		return false;
	}
	gEngine.stop ();
	gClip = std::move (c);
	gWavPath = path;
	return true;
}

void setInput (InputMode m)
{
	gEngine.stop ();
	gMode = m;
	if (m == InputMode::Wav && gClip.size () == 0 && !(gWavPath.size () && loadClip (gWavPath))) gMode = InputMode::Silence;
	if (m == InputMode::Mic && !gEngine.muteOutput)
		message (tr (L"マイクの音をそのままスピーカーに出すとハウリングします。ヘッドホンで聞いてください。\n(「出力」メニューでミュートもできます)",
		             L"Playing the microphone through speakers causes feedback. Please use headphones.\n(You can also mute the output from the Output menu.)"),
		         MB_ICONINFORMATION);
	startAudio ();
	saveSettings ();
	updateTitle ();
}

std::wstring pickFile (const wchar_t* filter, const std::wstring& initial)
{
	wchar_t file[MAX_PATH] = L"";
	OPENFILENAMEW ofn {};
	ofn.lStructSize = sizeof (ofn);
	ofn.hwndOwner = gWnd;
	ofn.lpstrFilter = filter;
	ofn.lpstrFile = file;
	ofn.nMaxFile = MAX_PATH;
	std::wstring dir = initial.empty () ? L"" : fs::path (initial).parent_path ().wstring ();
	ofn.lpstrInitialDir = dir.empty () ? nullptr : dir.c_str ();
	ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
	return GetOpenFileNameW (&ofn) ? file : L"";
}

// .vst3 はバンドル(フォルダ)が普通なので、ファイル選択では中のファイルを選んでもらう
std::wstring bundleOf (const std::wstring& file)
{
	fs::path p (file);
	fs::path b = p.parent_path ().parent_path ().parent_path ();
	if (p.parent_path ().filename () == L"x86_64-win" && b.extension () == L".vst3") return b.wstring ();
	return file;
}

//------------------------------------------------------------------------
HMENU buildMenu ()
{
	HMENU bar = CreateMenu ();
	HMENU file = CreatePopupMenu ();
	AppendMenuW (file, MF_STRING, kIdOpen, tr (L"プラグインを開く...\tCtrl+O", L"Open Plug-in...\tCtrl+O"));
	AppendMenuW (file, MF_STRING, kIdReload, tr (L"再読み込み\tCtrl+R", L"Reload\tCtrl+R"));
	AppendMenuW (file, MF_STRING, kIdClose, tr (L"閉じる(ビルドする前に)\tCtrl+W", L"Close (before building)\tCtrl+W"));
	AppendMenuW (file, MF_SEPARATOR, 0, nullptr);
	AppendMenuW (file, MF_STRING, kIdExit, tr (L"終了", L"Exit"));
	AppendMenuW (bar, MF_POPUP, reinterpret_cast<UINT_PTR> (file), tr (L"ファイル(&F)", L"&File"));
	AppendMenuW (bar, MF_POPUP, reinterpret_cast<UINT_PTR> (CreatePopupMenu ()), tr (L"プラグイン(&P)", L"&Plug-in"));
	HMENU in = CreatePopupMenu ();
	AppendMenuW (in, MF_STRING, kIdInSilence, tr (L"無音", L"Silence"));
	AppendMenuW (in, MF_STRING, kIdInMic, tr (L"マイク(既定の録音デバイス)", L"Microphone (default recording device)"));
	AppendMenuW (in, MF_STRING, kIdInWavLast, tr (L"WAV のループ", L"WAV loop"));
	AppendMenuW (in, MF_STRING, kIdInWav, tr (L"WAV ファイルを選ぶ...", L"Choose WAV File..."));
	AppendMenuW (bar, MF_POPUP, reinterpret_cast<UINT_PTR> (in), tr (L"入力(&I)", L"&Input"));
	HMENU out = CreatePopupMenu ();
	AppendMenuW (out, MF_STRING, kIdMute, tr (L"出力をミュート\tCtrl+M", L"Mute Output\tCtrl+M"));
	AppendMenuW (out, MF_STRING, kIdRestartAudio, tr (L"オーディオデバイスを開き直す", L"Reopen Audio Device"));
	AppendMenuW (bar, MF_POPUP, reinterpret_cast<UINT_PTR> (out), tr (L"出力(&O)", L"&Output"));
	HMENU lang = CreatePopupMenu ();
	AppendMenuW (lang, MF_STRING, kIdLangEn, L"English");
	AppendMenuW (lang, MF_STRING, kIdLangJa, L"日本語");
	CheckMenuRadioItem (lang, kIdLangEn, kIdLangJa, gJapanese ? kIdLangJa : kIdLangEn, MF_BYCOMMAND);
	AppendMenuW (bar, MF_POPUP, reinterpret_cast<UINT_PTR> (lang), tr (L"言語(&L)", L"&Language"));
	return bar;
}

void refreshMenus (HMENU popup)
{
	HMENU bar = GetMenu (gWnd);
	if (popup == GetSubMenu (bar, 1))
	{
		for (int n = GetMenuItemCount (popup); n > 0; --n) DeleteMenu (popup, 0, MF_BYPOSITION);
		scanDist ();
		for (size_t i = 0; i < gDistList.size (); ++i)
		{
			fs::path p (gDistList[i]);
			std::wstring label = p.stem ().wstring () + L"  (" + p.parent_path ().filename ().wstring () + L")";
			UINT flags = MF_STRING | (gDistList[i] == gPlugin.path () ? MF_CHECKED : 0);
			AppendMenuW (popup, flags, kIdDistBase + static_cast<UINT> (i), label.c_str ());
		}
		if (gDistList.empty ()) AppendMenuW (popup, MF_STRING | MF_GRAYED, 0, tr (L"(dist にプラグインがありません)", L"(No plug-ins in dist)"));
	}
	CheckMenuRadioItem (bar, kIdInSilence, kIdInWavLast,
	                    gMode == InputMode::Mic ? kIdInMic : gMode == InputMode::Wav ? kIdInWavLast : kIdInSilence, MF_BYCOMMAND);
	std::wstring wl = tr (L"WAV のループ", L"WAV loop");
	if (!gWavPath.empty ()) wl += L" (" + fs::path (gWavPath).filename ().wstring () + L")";
	ModifyMenuW (bar, kIdInWavLast, MF_BYCOMMAND | MF_STRING | (gWavPath.empty () ? MF_GRAYED : 0), kIdInWavLast, wl.c_str ());
	CheckMenuRadioItem (bar, kIdInSilence, kIdInWavLast,
	                    gMode == InputMode::Mic ? kIdInMic : gMode == InputMode::Wav ? kIdInWavLast : kIdInSilence, MF_BYCOMMAND);
	CheckMenuItem (bar, kIdMute, MF_BYCOMMAND | (gEngine.muteOutput ? MF_CHECKED : MF_UNCHECKED));
	EnableMenuItem (bar, kIdReload, MF_BYCOMMAND | (gLastPlugin.empty () ? MF_GRAYED : MF_ENABLED));
	EnableMenuItem (bar, kIdClose, MF_BYCOMMAND | (gPlugin.loaded () ? MF_ENABLED : MF_GRAYED));
}

// 画面の言語を決める。プラグインの画面も同じ言語になるように、環境変数でも渡す(common の lang.h)
void applyLanguage (bool japanese)
{
	gJapanese = japanese;
	SetEnvironmentVariableW (L"MADOI_UI_LANG", japanese ? L"ja" : L"en");
}

void changeLanguage (bool japanese)
{
	if (japanese == gJapanese) return;
	applyLanguage (japanese);
	iniSet (L"Language", japanese ? L"ja" : L"en");
	HMENU old = GetMenu (gWnd);
	SetMenu (gWnd, buildMenu ());
	DestroyMenu (old);
	InvalidateRect (gWnd, nullptr, TRUE);
	updateTitle ();
	// プラグインは DLL を読み込んだときの言語のままなので、読み込み直す(状態は引き継ぐ)
	if (gPlugin.loaded ())
	{
		const std::wstring path = gPlugin.path ();
		openPlugin (path);
	}
}

void onCommand (UINT id)
{
	switch (id)
	{
	case kIdOpen:
	{
		std::wstring f = pickFile (tr (L"VST3 プラグイン (*.vst3)\0*.vst3\0", L"VST3 plug-ins (*.vst3)\0*.vst3\0"), gLastPlugin);
		if (!f.empty ()) openPlugin (bundleOf (f));
		break;
	}
	case kIdReload:
		if (!gLastPlugin.empty ()) openPlugin (gLastPlugin);
		break;
	case kIdClose: closePlugin (); break;
	case kIdExit: PostMessageW (gWnd, WM_CLOSE, 0, 0); break;
	case kIdInSilence: setInput (InputMode::Silence); break;
	case kIdInMic: setInput (InputMode::Mic); break;
	case kIdInWavLast: setInput (InputMode::Wav); break;
	case kIdInWav:
	{
		std::wstring f = pickFile (L"WAV (*.wav)\0*.wav\0", gWavPath);
		if (!f.empty () && loadClip (f)) setInput (InputMode::Wav);
		break;
	}
	case kIdMute:
		gEngine.muteOutput = !gEngine.muteOutput;
		saveSettings ();
		updateTitle ();
		break;
	case kIdRestartAudio:
	{
		gEngine.stop ();
		gPlugin.stop ();
		std::wstring err;
		if (!gEngine.open (err)) message (err);
		if (!gWavPath.empty () && gMode == InputMode::Wav) loadClip (gWavPath); // レートが変わったかもしれない
		if (gPlugin.loaded () && gEngine.isOpen () && !gPlugin.start (gEngine.sampleRate (), gEngine.maxBlock (), err)) message (err);
		startAudio ();
		updateTitle ();
		break;
	}
	case kIdLangEn: changeLanguage (false); break;
	case kIdLangJa: changeLanguage (true); break;
	default:
		if (id >= kIdDistBase && id < kIdDistBase + gDistList.size ()) openPlugin (gDistList[id - kIdDistBase]);
		break;
	}
}

void onDropFiles (HDROP drop)
{
	wchar_t file[MAX_PATH];
	if (DragQueryFileW (drop, 0, file, MAX_PATH))
	{
		fs::path p (file);
		std::wstring ext = p.extension ().wstring ();
		std::transform (ext.begin (), ext.end (), ext.begin (), ::towlower);
		if (ext == L".wav")
		{
			if (loadClip (file)) setInput (InputMode::Wav);
		}
		else if (ext == L".vst3")
			openPlugin (bundleOf (file));
	}
	DragFinish (drop);
}

LRESULT CALLBACK wndProc (HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
	switch (msg)
	{
	case WM_COMMAND:
		if (HIWORD (wp) == 0 || HIWORD (wp) == 1) onCommand (LOWORD (wp));
		return 0;
	case WM_INITMENUPOPUP:
		refreshMenus (reinterpret_cast<HMENU> (wp));
		return 0;
	case WM_DROPFILES:
		onDropFiles (reinterpret_cast<HDROP> (wp));
		return 0;
	case WM_TIMER:
		if (wp == kTimerTitle) updateTitle ();
		return 0;
	case WM_SIZE:
		if (gView && !gInResize && wp != SIZE_MINIMIZED)
		{
			ViewRect r (0, 0, LOWORD (lp), HIWORD (lp));
			if (gView->canResize () == kResultTrue)
			{
				gView->checkSizeConstraint (&r);
				if (r.getWidth () != LOWORD (lp) || r.getHeight () != HIWORD (lp)) setClientSize (r.getWidth (), r.getHeight ());
				gView->onSize (&r);
			}
			else if (gView->getSize (&r) == kResultOk)
				setClientSize (r.getWidth (), r.getHeight ());
		}
		return 0;
	case WM_DPICHANGED:
	{
		const RECT* s = reinterpret_cast<const RECT*> (lp);
		SetWindowPos (hwnd, nullptr, s->left, s->top, s->right - s->left, s->bottom - s->top, SWP_NOZORDER | SWP_NOACTIVATE);
		applyContentScale ();
		return 0;
	}
	case WM_PAINT:
	{
		PAINTSTRUCT ps;
		HDC dc = BeginPaint (hwnd, &ps);
		if (!gView)
		{
			RECT r;
			GetClientRect (hwnd, &r);
			FillRect (dc, &r, reinterpret_cast<HBRUSH> (COLOR_WINDOW + 1));
			SetBkMode (dc, TRANSPARENT);
			const wchar_t* t = tr (L"「プラグイン」メニューから選ぶか、.vst3 をここにドロップしてください。\n"
			                       L"WAV をドロップすると、入力がその WAV のループになります。",
			                       L"Choose a plug-in from the Plug-in menu, or drop a .vst3 here.\n"
			                       L"Drop a WAV file to loop it as the input.");
			DrawTextW (dc, t, -1, &r, DT_CENTER | DT_VCENTER | DT_WORDBREAK);
		}
		EndPaint (hwnd, &ps);
		return 0;
	}
	case WM_CLOSE:
		step (tr (L"終了処理", L"Shutting down"));
		gEngine.stop ();
		savePluginState ();
		saveSettings ();
		closeView ();
		gPlugin.unload ();
		gEngine.close ();
		DestroyWindow (hwnd);
		return 0;
	case WM_DESTROY:
		gWnd = nullptr; // 見張りスレッドが「応答なし」と誤って書かないように
		PostQuitMessage (0);
		return 0;
	}
	return DefWindowProcW (hwnd, msg, wp, lp);
}

} // namespace

int WINAPI wWinMain (HINSTANCE inst, HINSTANCE, PWSTR, int show)
{
	SetProcessDpiAwarenessContext (DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	CoInitializeEx (nullptr, COINIT_APARTMENTTHREADED);
	{
		std::error_code ec;
		fs::remove (settingsDir () / L"host.log", ec);
	}
	applyLanguage (iniGet (L"Language", L"en") == L"ja"); // 初期は英語
	step (tr (L"起動", L"Startup"));
	// Shift を押しながら起動すると、前回のプラグインを開かない(固まるプラグインからの脱出用)
	const bool skipPlugin = (GetAsyncKeyState (VK_SHIFT) & 0x8000) != 0;

	WNDCLASSEXW wc {sizeof (wc)};
	wc.lpfnWndProc = wndProc;
	wc.hInstance = inst;
	wc.hCursor = LoadCursorW (nullptr, IDC_ARROW);
	wc.hIcon = LoadIconW (nullptr, IDI_APPLICATION);
	wc.lpszClassName = L"MadoiHostWindow";
	RegisterClassExW (&wc);

	int x = _wtoi (iniGet (L"X", L"-32768").c_str ());
	int y = _wtoi (iniGet (L"Y", L"-32768").c_str ());
	if (x == -32768 || y == -32768) x = y = CW_USEDEFAULT;
	gWnd = CreateWindowExW (0, wc.lpszClassName, kAppTitle, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, x, y, 900, 500,
	                        nullptr, buildMenu (), inst, nullptr);
	DragAcceptFiles (gWnd, TRUE);
	ShowWindow (gWnd, show);
	UpdateWindow (gWnd);
	std::thread watch (watchdog);

	ACCEL acc[] = {
	    {FCONTROL | FVIRTKEY, 'O', kIdOpen},
	    {FCONTROL | FVIRTKEY, 'R', kIdReload},
	    {FCONTROL | FVIRTKEY, 'W', kIdClose},
	    {FCONTROL | FVIRTKEY, 'M', kIdMute},
	};
	HACCEL accel = CreateAcceleratorTableW (acc, 4);

	// 設定の復元
	gWavPath = iniGet (L"Wav");
	gEngine.muteOutput = iniGet (L"Mute", L"0") == L"1";
	gMode = static_cast<InputMode> (std::clamp (_wtoi (iniGet (L"Input", L"0").c_str ()), 0, 2));
	std::wstring err;
	if (!gEngine.open (err)) message (err + tr (L"\n\n音は出ませんが、画面の確認はできます。", L"\n\nThere will be no sound, but you can still check the plug-in window."));
	if (gMode == InputMode::Wav && !(gWavPath.size () && loadClip (gWavPath))) gMode = InputMode::Silence;

	// コマンドラインのプラグイン > 前回のプラグイン
	int argc = 0;
	LPWSTR* argv = CommandLineToArgvW (GetCommandLineW (), &argc);
	// 前回、プラグインを開いている途中で終わっていたら(固まって強制終了など)、
	// 自動では開かず、保存した状態は .bad に名前を変えて取っておく(原因調べ用)
	bool crashed = false;
	const std::wstring opening = iniGet (L"Opening");
	if (!opening.empty ())
	{
		crashed = true;
		iniSet (L"Opening", L"");
		hlog (tr (L"前回はプラグインを開いている途中で終わっていました: %ls", L"The last session ended while opening a plug-in: %ls"), opening.c_str ());
		std::error_code ec2;
		for (auto& e : fs::directory_iterator (settingsDir (), ec2))
		{
			if (e.path ().extension () != L".state")
				continue;
			const std::wstring stem = e.path ().stem ().wstring ();
			if (opening.find (stem) != std::wstring::npos)
			{
				fs::path bad = e.path ();
				bad += L".bad";
				fs::remove (bad, ec2);
				fs::rename (e.path (), bad, ec2);
				hlog (tr (L"状態ファイルを退避しました: %ls", L"Moved the state file aside: %ls"), bad.c_str ());
			}
		}
		message (tr (L"前回、プラグインを開いている途中で MadoiHost が終了していました。\n"
		             L"念のため今回は自動で開かず、保存していた状態も使いません(.state.bad に名前を変えて残してあります)。\n\n",
		             L"MadoiHost closed last time while it was opening a plug-in.\n"
		             L"To be safe, the plug-in is not opened automatically and its saved state is not used "
		             L"(the state was kept and renamed to .state.bad).\n\n") +
		             opening,
		         MB_ICONINFORMATION);
	}
	std::wstring plugin = argc > 1 ? argv[1] : (skipPlugin || crashed ? L"" : iniGet (L"Plugin"));
	if (skipPlugin)
		hlog (tr (L"Shift が押されていたので、前回のプラグインは開きません", L"Shift was held down, so the last plug-in is not opened"));
	LocalFree (argv);
	std::error_code ec;
	if (!plugin.empty () && fs::exists (plugin, ec))
		openPlugin (plugin);
	else
	{
		startAudio ();
		updateTitle ();
	}
	SetTimer (gWnd, kTimerTitle, 500, nullptr);

	MSG m;
	while (GetMessageW (&m, nullptr, 0, 0))
	{
		// プラグインの画面がフォーカスを持っていても、ショートカットは本体で受ける
		if (TranslateAcceleratorW (gWnd, accel, &m)) continue;
		TranslateMessage (&m);
		DispatchMessageW (&m);
	}
	gQuitWatch = true;
	watch.join ();
	hlog (tr (L"終了", L"Exit"));
	DestroyAcceleratorTable (accel);
	CoUninitialize ();
	return 0;
}
