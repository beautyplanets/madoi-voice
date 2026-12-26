// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
// MadoiRender: VST3 プラグインで WAV をオフライン処理するコマンドラインツール
//   プラグインの動きを実験データとして取るためのもの。
//   出力パラメータ(フェーダーなど)の動きを CSV に書き出す。
//
//   MadoiRender classes <plugin>
//   MadoiRender params  <plugin> [--class 名前] [--state ファイル] [--set 名前=値]...
//   MadoiRender edit    <plugin> [--class 名前] [--state ファイル] --save ファイル [--sr 48000]
//   MadoiRender render  <plugin> [--class 名前] [--state ファイル] [--set 名前=値]...
//                       --in 入力.wav [--sc サイドチェーン.wav] --out 出力.wav [--log 出力.csv]
//                       [--block 512] [--offline] [--no-compensate] [--tail 秒]
//   MadoiRender stress  <plugin> [--class 名前] [--minutes 60] [--seed 1] [--editor]
#include "renderhost.h"
#include "stress.h"
#include "wavio.h"

#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cwchar>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using namespace MadoiRender;
namespace fs = std::filesystem;

namespace {

//------------------------------------------------------------------------
// 表示(コンソールなら UTF-16 のまま、リダイレクト先には UTF-8 で)
void outRaw (const std::wstring& s, bool toErr = false)
{
	HANDLE h = GetStdHandle (toErr ? STD_ERROR_HANDLE : STD_OUTPUT_HANDLE);
	DWORD mode = 0;
	if (GetConsoleMode (h, &mode))
	{
		DWORD w = 0;
		WriteConsoleW (h, s.c_str (), static_cast<DWORD> (s.size ()), &w, nullptr);
	}
	else
	{
		std::string u = toUtf8 (s);
		FILE* f = toErr ? stderr : stdout;
		fwrite (u.data (), 1, u.size (), f);
		fflush (f);
	}
}

void say (const wchar_t* fmt, ...)
{
	wchar_t buf[4096];
	va_list ap;
	va_start (ap, fmt);
	vswprintf (buf, 4096, fmt, ap);
	va_end (ap);
	outRaw (buf);
}

int fail (const std::wstring& msg)
{
	outRaw (L"エラー: " + msg + L"\n", true);
	return 1;
}

std::wstring lower (std::wstring s)
{
	for (auto& c : s) c = static_cast<wchar_t> (towlower (c));
	return s;
}

std::wstring trim (const std::wstring& s)
{
	size_t a = s.find_first_not_of (L" \t");
	size_t b = s.find_last_not_of (L" \t");
	return a == std::wstring::npos ? L"" : s.substr (a, b - a + 1);
}

// 文字列の先頭の数値を読む(読めなければ false)
bool leadingNumber (const std::wstring& s, double& v)
{
	const wchar_t* p = s.c_str ();
	while (*p == L' ' || *p == L'+') ++p;
	if (_wcsnicmp (p, L"-inf", 4) == 0) { v = -1e9; return true; }
	if (_wcsnicmp (p, L"inf", 3) == 0) { v = 1e9; return true; }
	wchar_t* e = nullptr;
	v = wcstod (p, &e);
	return e != p;
}

//------------------------------------------------------------------------
struct Args
{
	std::wstring cmd, plugin, cls, state, save, in, sc, out, log;
	std::vector<std::wstring> sets;
	int block = 512;
	double sr = 48000.0;
	double tail = 0.0;
	double minutes = 60.0;
	int seed = 1;
	bool editor = false;
	bool offline = false;
	bool compensate = true;
};

bool parseArgs (int argc, wchar_t** argv, Args& a, std::wstring& err)
{
	if (argc < 3)
	{
		err = L"引数が足りません";
		return false;
	}
	a.cmd = lower (argv[1]);
	a.plugin = argv[2];
	for (int i = 3; i < argc; ++i)
	{
		std::wstring k = argv[i];
		auto next = [&] (std::wstring& dst) {
			if (i + 1 >= argc)
			{
				err = k + L" の後に値がありません";
				return false;
			}
			dst = argv[++i];
			return true;
		};
		std::wstring v;
		if (k == L"--class") { if (!next (a.cls)) return false; }
		else if (k == L"--state") { if (!next (a.state)) return false; }
		else if (k == L"--save") { if (!next (a.save)) return false; }
		else if (k == L"--in") { if (!next (a.in)) return false; }
		else if (k == L"--sc") { if (!next (a.sc)) return false; }
		else if (k == L"--out") { if (!next (a.out)) return false; }
		else if (k == L"--log") { if (!next (a.log)) return false; }
		else if (k == L"--set") { if (!next (v)) return false; a.sets.push_back (v); }
		else if (k == L"--block") { if (!next (v)) return false; a.block = std::max (16, _wtoi (v.c_str ())); }
		else if (k == L"--sr") { if (!next (v)) return false; a.sr = _wtof (v.c_str ()); }
		else if (k == L"--tail") { if (!next (v)) return false; a.tail = std::max (0.0, _wtof (v.c_str ())); }
		else if (k == L"--minutes") { if (!next (v)) return false; a.minutes = std::max (0.0, _wtof (v.c_str ())); }
		else if (k == L"--seed") { if (!next (v)) return false; a.seed = _wtoi (v.c_str ()); }
		else if (k == L"--editor") a.editor = true;
		else if (k == L"--offline") a.offline = true;
		else if (k == L"--no-compensate") a.compensate = false;
		else
		{
			err = L"知らないオプションです: " + k;
			return false;
		}
	}
	return true;
}

void usage ()
{
	say (L"MadoiRender: VST3 プラグインで WAV をオフライン処理する\n\n"
	     L"  MadoiRender classes <plugin>\n"
	     L"      ファイルに入っているエフェクトのクラス一覧\n"
	     L"  MadoiRender params <plugin> [--class 名前] [--state ファイル] [--set 名前=値]...\n"
	     L"      パラメータの一覧(ID・名前・現在値・選べる値)\n"
	     L"  MadoiRender edit <plugin> [--class 名前] [--state ファイル] --save ファイル [--sr 48000]\n"
	     L"      プラグインの画面を開く。閉じると状態を --save に保存する(render の --state で使う)\n"
	     L"  MadoiRender render <plugin> [--class 名前] [--state ファイル] [--set 名前=値]...\n"
	     L"      --in 入力.wav [--sc サイドチェーン.wav] --out 出力.wav [--log 出力.csv]\n"
	     L"      [--block 512] [--offline] [--no-compensate] [--tail 秒]\n"
	     L"  MadoiRender stress <plugin> [--class 名前] [--minutes 60] [--seed 1] [--editor]\n"
	     L"      設定を変えながら長時間分の音を通す自動テスト。--editor で画面の開け閉めも試す。合格なら終了コード 0\n\n"
	     L"  --set の値: 表示どおりの文字列か数値(例: \"Target=-18\"、\"Attack=Fast\")。n:0.25 なら正規化値\n"
	     L"  名前は大文字小文字を区別しない。完全一致がなければ部分一致(1 個だけのとき)。#数字 なら ID\n"
	     L"  出力は 32bit 浮動小数の WAV。プラグインの遅延の分は詰めて、入力と時刻をそろえる(--no-compensate で詰めない)\n"
	     L"  --log には、プラグインが出す出力パラメータ(メーター・フェーダーなど)の変化を書く\n");
}

//------------------------------------------------------------------------
// パラメータ
struct ParamDesc
{
	ParamID id = 0;
	std::wstring title, shortTitle, units;
	int32 steps = 0;
	int32 flags = 0;
	double def = 0;
};

std::vector<ParamDesc> listParams (IEditController* c)
{
	std::vector<ParamDesc> v;
	if (!c) return v;
	for (int32 i = 0; i < c->getParameterCount (); ++i)
	{
		ParameterInfo pi {};
		if (c->getParameterInfo (i, pi) != kResultOk) continue;
		v.push_back ({pi.id, fromTChar (pi.title), fromTChar (pi.shortTitle), fromTChar (pi.units), pi.stepCount, pi.flags,
		              pi.defaultNormalizedValue});
	}
	return v;
}

std::wstring valueString (IEditController* c, ParamID id, ParamValue v)
{
	String128 s {};
	if (c->getParamStringByValue (id, v, s) == kResultOk) return trim (fromTChar (s));
	return L"";
}

std::wstring flagText (int32 f)
{
	std::wstring s;
	if (f & ParameterInfo::kIsReadOnly) s += L" 読取専用";
	if (f & ParameterInfo::kIsHidden) s += L" 非表示";
	if (f & ParameterInfo::kIsList) s += L" リスト";
	if (f & ParameterInfo::kIsBypass) s += L" バイパス";
	if (f & ParameterInfo::kIsProgramChange) s += L" プログラム";
	if (!(f & ParameterInfo::kCanAutomate)) s += L" 自動化不可";
	return s;
}

const ParamDesc* findParam (const std::vector<ParamDesc>& ps, const std::wstring& name, std::wstring& err)
{
	if (!name.empty () && name[0] == L'#')
	{
		ParamID id = static_cast<ParamID> (wcstoul (name.c_str () + 1, nullptr, 10));
		for (auto& p : ps)
			if (p.id == id) return &p;
		err = L"ID " + name + L" のパラメータがありません";
		return nullptr;
	}
	std::wstring q = lower (trim (name));
	for (auto& p : ps)
		if (lower (p.title) == q || lower (p.shortTitle) == q) return &p;
	std::vector<const ParamDesc*> hits;
	for (auto& p : ps)
		if (lower (p.title).find (q) != std::wstring::npos) hits.push_back (&p);
	if (hits.size () == 1) return hits[0];
	err = hits.empty () ? L"パラメータ「" + name + L"」が見つかりません(params で一覧を見てください)"
	                    : L"パラメータ「" + name + L"」に当てはまるものが複数あります:";
	for (auto* h : hits) err += L"\n  " + h->title;
	return nullptr;
}

// 値の文字列 → 正規化値
bool resolveValue (IEditController* c, const ParamDesc& p, const std::wstring& valIn, double& out, std::wstring& err)
{
	std::wstring val = trim (valIn);
	if (val.size () > 2 && (val[0] == L'n' || val[0] == L'N') && val[1] == L':')
	{
		out = std::clamp (_wtof (val.c_str () + 2), 0.0, 1.0);
		return true;
	}
	// 1. 段階のあるパラメータは、全部の値の表示と比べる
	if (p.steps > 0 && p.steps <= 1000)
	{
		std::wstring q = lower (val);
		for (int32 k = 0; k <= p.steps; ++k)
		{
			double n = static_cast<double> (k) / p.steps;
			if (lower (valueString (c, p.id, n)) == q)
			{
				out = n;
				return true;
			}
		}
	}
	// 2. プラグインの変換に任せて、表示が合うか確かめる
	std::u16string u (val.begin (), val.end ());
	ParamValue n = 0;
	if (c->getParamValueByString (p.id, const_cast<TChar*> (reinterpret_cast<const TChar*> (u.c_str ())), n) == kResultOk)
	{
		std::wstring back = valueString (c, p.id, n);
		double a = 0, b = 0;
		if (lower (back) == lower (val) || (leadingNumber (back, a) && leadingNumber (val, b) && std::fabs (a - b) < 0.051))
		{
			out = std::clamp (n, 0.0, 1.0);
			return true;
		}
	}
	// 3. 数値なら、表示の数値がいちばん近いところを探す
	double target = 0;
	if (!leadingNumber (val, target))
	{
		err = L"値「" + val + L"」を " + p.title + L" に設定できません";
		return false;
	}
	const int N = p.steps > 0 ? p.steps : 4000;
	double best = -1, bestErr = 1e300;
	for (int k = 0; k <= N; ++k)
	{
		double nn = static_cast<double> (k) / N, x = 0;
		if (!leadingNumber (valueString (c, p.id, nn), x)) continue;
		double e = std::fabs (x - target);
		if (e < bestErr)
		{
			bestErr = e;
			best = nn;
		}
	}
	if (best < 0)
	{
		err = p.title + L" の表示を数値として読めません(n:0.5 のように正規化値で指定してください)";
		return false;
	}
	// 連続値は、隣どうしの間を二分探索して詰める
	if (p.steps == 0)
	{
		double lo = std::max (0.0, best - 1.0 / N), hi = std::min (1.0, best + 1.0 / N);
		double xlo = 0, xhi = 0;
		leadingNumber (valueString (c, p.id, lo), xlo);
		leadingNumber (valueString (c, p.id, hi), xhi);
		bool up = xhi >= xlo;
		for (int it = 0; it < 30; ++it)
		{
			double mid = 0.5 * (lo + hi), xm = 0;
			if (!leadingNumber (valueString (c, p.id, mid), xm)) break;
			if ((xm < target) == up) lo = mid; else hi = mid;
			double e = std::fabs (xm - target);
			if (e < bestErr)
			{
				bestErr = e;
				best = mid;
			}
		}
	}
	out = best;
	return true;
}

struct PendingSet
{
	ParamID id;
	double value;
};

bool applySets (RenderPlugin& pl, const std::vector<std::wstring>& sets, std::vector<PendingSet>& pending)
{
	auto* c = pl.controller ();
	if (!c)
	{
		if (!sets.empty ()) fail (L"コントローラが無いので --set を使えません");
		return sets.empty ();
	}
	auto ps = listParams (c);
	for (auto& s : sets)
	{
		size_t eq = s.rfind (L'=');
		if (eq == std::wstring::npos)
		{
			fail (L"--set は 名前=値 の形で: " + s);
			return false;
		}
		std::wstring err;
		const ParamDesc* p = findParam (ps, s.substr (0, eq), err);
		double n = 0;
		if (!p || !resolveValue (c, *p, s.substr (eq + 1), n, err))
		{
			fail (err);
			return false;
		}
		c->setParamNormalized (p->id, n);
		pending.push_back ({p->id, n});
		say (L"  設定: %ls = %ls (n=%.6f)\n", p->title.c_str (), valueString (c, p->id, n).c_str (), n);
	}
	return true;
}

std::vector<char> readFile (const std::wstring& path)
{
	std::ifstream f (fs::path (path), std::ios::binary);
	return std::vector<char> ((std::istreambuf_iterator<char> (f)), std::istreambuf_iterator<char> ());
}

bool writeFile (const std::wstring& path, const std::vector<char>& d)
{
	std::ofstream f (fs::path (path), std::ios::binary);
	f.write (d.data (), static_cast<std::streamsize> (d.size ()));
	return static_cast<bool> (f);
}

void pumpMessages ()
{
	MSG m;
	while (PeekMessageW (&m, nullptr, 0, 0, PM_REMOVE))
	{
		TranslateMessage (&m);
		DispatchMessageW (&m);
	}
}

// プラグインを開いてクラスを作り、状態と --set を当てる
bool openPlugin (RenderPlugin& pl, const Args& a, std::vector<PendingSet>& pending)
{
	std::wstring err;
	if (!pl.openModule (a.plugin, err)) return fail (err), false;
	if (!pl.create (a.cls, err)) return fail (err), false;
	say (L"クラス: %ls\n", pl.className ().c_str ());
	if (!a.state.empty ())
	{
		auto d = readFile (a.state);
		if (d.empty ()) return fail (L"状態ファイルを読めません: " + a.state), false;
		if (!pl.loadState (d)) return fail (L"状態を読み込めません(MadoiRender / MadoiHost の .state のみ): " + a.state), false;
		say (L"状態: %ls\n", a.state.c_str ());
	}
	return applySets (pl, a.sets, pending);
}

void printParams (IEditController* c, std::wstring* dumpTo = nullptr)
{
	auto ps = listParams (c);
	std::wstring all;
	for (auto& p : ps)
	{
		double v = c->getParamNormalized (p.id);
		wchar_t line[1024];
		swprintf (line, 1024, L"#%-10u %-28ls = %-14ls n=%.6f 既定=%.6f 段階=%d%ls%ls%ls\n", p.id, p.title.c_str (),
		          valueString (c, p.id, v).c_str (), v, p.def, p.steps, p.units.empty () ? L"" : L" 単位=",
		          p.units.c_str (), flagText (p.flags).c_str ());
		all += line;
		if (p.steps > 0 && p.steps <= 24)
		{
			all += L"             選べる値:";
			for (int32 k = 0; k <= p.steps; ++k) all += L" [" + valueString (c, p.id, static_cast<double> (k) / p.steps) + L"]";
			all += L"\n";
		}
	}
	if (dumpTo) *dumpTo += all;
	else outRaw (all);
}

//------------------------------------------------------------------------
int cmdClasses (const Args& a)
{
	RenderPlugin pl;
	std::wstring err;
	if (!pl.openModule (a.plugin, err)) return fail (err);
	auto list = pl.classes ();
	for (auto& e : list)
		say (L"%ls\t%ls\t%ls %ls\n", e.name.c_str (), e.subCategories.c_str (), e.vendor.c_str (), e.version.c_str ());
	say (L"(%d 個)\n", static_cast<int> (list.size ()));
	return 0;
}

int cmdParams (const Args& a)
{
	RenderPlugin pl;
	std::vector<PendingSet> pending;
	if (!openPlugin (pl, a, pending)) return 1;
	for (auto& b : pl.inputBuses ()) say (L"入力バス: %ls (%d ch%ls)\n", b.name.c_str (), b.channels, b.aux ? L", Aux" : L"");
	for (auto& b : pl.outputBuses ()) say (L"出力バス: %ls (%d ch%ls)\n", b.name.c_str (), b.channels, b.aux ? L", Aux" : L"");
	if (!pl.controller ()) return fail (L"コントローラがありません");
	printParams (pl.controller ());
	return 0;
}

//------------------------------------------------------------------------
// edit: 画面を開いて、閉じたら状態を保存
struct EditCtx
{
	RenderPlugin* pl = nullptr;
	IPlugView* view = nullptr;
	int32 block = 480;
	std::vector<std::vector<float>> bufs;
	std::vector<float*> inP, scP, outP;
	ParamChanges inCh, outCh;
	std::wstring savePath;
	bool saved = false;
};
EditCtx gEdit;

void editProcessBlock ()
{
	auto& e = gEdit;
	if (!e.pl->started ()) return;
	for (auto& b : e.bufs) std::fill (b.begin (), b.end (), 0.f);
	e.inCh.clear ();
	e.outCh.clear ();
	e.pl->transfer ().drainTo (e.inCh);
	e.pl->process (e.inP.data (), e.scP.empty () ? nullptr : e.scP.data (), e.outP.data (), e.block, e.inCh, e.outCh);
	// 出力パラメータはコントローラへ返す(画面のメーターなど)
	for (int32 i = 0; i < e.outCh.getParameterCount (); ++i)
	{
		auto* q = e.outCh.getParameterData (i);
		int32 n = q->getPointCount (), off = 0;
		ParamValue v = 0;
		if (n > 0 && q->getPoint (n - 1, off, v) == kResultOk) e.pl->controller ()->setParamNormalized (q->getParameterId (), v);
	}
}

void editSave ()
{
	auto& e = gEdit;
	if (e.saved) return;
	editProcessBlock (); // 画面で変えた値をプロセッサへ渡し切る
	editProcessBlock ();
	if (writeFile (e.savePath, e.pl->saveState ()))
	{
		say (L"状態を保存しました: %ls\n", e.savePath.c_str ());
		e.saved = true;
	}
	else
		fail (L"保存できません: " + e.savePath);
}

LRESULT CALLBACK editProc (HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
	switch (msg)
	{
	case WM_TIMER: editProcessBlock (); return 0;
	case WM_CLOSE:
		editSave ();
		if (gEdit.view)
		{
			gEdit.view->removed ();
			gEdit.view->setFrame (nullptr);
			gEdit.view->release ();
			gEdit.view = nullptr;
		}
		DestroyWindow (h);
		return 0;
	case WM_SIZE:
		if (gEdit.view)
		{
			ViewRect r (0, 0, LOWORD (lp), HIWORD (lp));
			gEdit.view->onSize (&r);
		}
		return 0;
	case WM_DESTROY: PostQuitMessage (0); return 0;
	}
	return DefWindowProcW (h, msg, wp, lp);
}

void setClient (HWND h, int w, int hh)
{
	RECT r {0, 0, w, hh};
	AdjustWindowRectExForDpi (&r, WS_OVERLAPPEDWINDOW, FALSE, 0, GetDpiForWindow (h));
	SetWindowPos (h, nullptr, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

int cmdEdit (const Args& a)
{
	if (a.save.empty ()) return fail (L"edit には --save が要ります");
	RenderPlugin pl;
	std::vector<PendingSet> pending;
	if (!openPlugin (pl, a, pending)) return 1;
	if (!pl.controller ()) return fail (L"コントローラがありません");
	std::wstring err;
	if (!pl.configure (2, false, err)) return fail (err);
	gEdit.block = static_cast<int32> (a.sr / 100.0);
	if (!pl.start (a.sr, gEdit.block, kRealtime, err)) return fail (err);
	gEdit.pl = &pl;
	gEdit.savePath = a.save;
	int32 nin = pl.mainInChannels (), nsc = pl.scChannels (), nout = pl.mainOutChannels ();
	gEdit.bufs.assign (nin + nsc + nout, std::vector<float> (gEdit.block, 0.f));
	for (int32 i = 0; i < nin; ++i) gEdit.inP.push_back (gEdit.bufs[i].data ());
	for (int32 i = 0; i < nout; ++i) gEdit.outP.push_back (gEdit.bufs[nin + nsc + i].data ());
	pl.transfer ().clear ();
	for (auto& p : pending) pl.transfer ().push (p.id, p.value);

	WNDCLASSW wc {};
	wc.lpfnWndProc = editProc;
	wc.hInstance = GetModuleHandleW (nullptr);
	wc.lpszClassName = L"MadoiRenderEdit";
	wc.hCursor = LoadCursor (nullptr, IDC_ARROW);
	wc.hbrBackground = reinterpret_cast<HBRUSH> (COLOR_WINDOW + 1);
	RegisterClassW (&wc);
	std::wstring title = L"MadoiRender - " + pl.className () + L"(閉じると保存)";
	HWND h = CreateWindowExW (0, wc.lpszClassName, title.c_str (), WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 800, 500,
	                          nullptr, nullptr, wc.hInstance, nullptr);
	pl.frame ().onResize = [h] (IPlugView* v, ViewRect* r) {
		setClient (h, r->getWidth (), r->getHeight ());
		v->onSize (r);
		return true;
	};
	gEdit.view = pl.controller ()->createView (ViewType::kEditor);
	if (gEdit.view && gEdit.view->isPlatformTypeSupported (kPlatformTypeHWND) == kResultTrue)
	{
		gEdit.view->setFrame (&pl.frame ());
		void* obj = nullptr;
		if (gEdit.view->queryInterface (IPlugViewContentScaleSupport::iid, &obj) == kResultOk && obj)
		{
			auto* cs = static_cast<IPlugViewContentScaleSupport*> (obj);
			cs->setContentScaleFactor (GetDpiForWindow (h) / 96.0f);
			cs->release ();
		}
		ViewRect vr;
		if (gEdit.view->getSize (&vr) == kResultOk && vr.getWidth () > 0) setClient (h, vr.getWidth (), vr.getHeight ());
		if (gEdit.view->attached (h, kPlatformTypeHWND) != kResultOk)
		{
			gEdit.view->setFrame (nullptr);
			gEdit.view->release ();
			gEdit.view = nullptr;
		}
	}
	else if (gEdit.view)
	{
		gEdit.view->release ();
		gEdit.view = nullptr;
	}
	if (!gEdit.view) say (L"プラグインの画面を開けませんでした(ウィンドウを閉じれば今の状態を保存します)\n");
	ShowWindow (h, SW_SHOW);
	SetTimer (h, 1, 10, nullptr);
	say (L"画面で設定してから、ウィンドウを閉じてください\n");
	MSG m;
	while (GetMessageW (&m, nullptr, 0, 0) > 0)
	{
		TranslateMessage (&m);
		DispatchMessageW (&m);
	}
	pl.stop ();
	return gEdit.saved ? 0 : 1;
}

//------------------------------------------------------------------------
int cmdRender (const Args& a)
{
	if (a.in.empty () || a.out.empty ()) return fail (L"render には --in と --out が要ります");
	std::wstring err;
	Wav in, sc;
	if (!readWav (a.in, in, err)) return fail (err);
	const bool useSc = !a.sc.empty ();
	if (useSc)
	{
		if (!readWav (a.sc, sc, err)) return fail (err);
		if (sc.sampleRate != in.sampleRate) return fail (L"入力とサイドチェーンのサンプルレートが違います");
		for (auto& c : sc.ch) c.resize (in.frames (), 0.f);
	}

	RenderPlugin pl;
	std::vector<PendingSet> pending;
	if (!openPlugin (pl, a, pending)) return 1;
	if (!pl.configure (in.channels () >= 2 ? 2 : 1, useSc, err)) return fail (err);
	const int32 block = a.block;
	if (!pl.start (in.sampleRate, block, a.offline ? kOffline : kRealtime, err)) return fail (err);
	auto* ctrl = pl.controller ();

	const int32 lat = pl.latency ();
	const int32 nin = pl.mainInChannels (), nsc = useSc ? pl.scChannels () : 0, nout = pl.mainOutChannels ();
	const size_t frames = in.frames ();
	const size_t tail = static_cast<size_t> (a.tail * in.sampleRate);
	const size_t outLen = frames + tail;
	const size_t shift = a.compensate ? static_cast<size_t> (lat) : 0;
	const size_t total = outLen + shift;
	say (L"入力: %ls (%d Hz, %d ch, %.2f 秒)\n", a.in.c_str (), in.sampleRate, in.channels (), frames / double (in.sampleRate));
	say (L"バス: 入力 %d ch / サイドチェーン %d ch / 出力 %d ch、遅延 %d サンプル、ブロック %d\n", nin, nsc, nout, lat, block);

	// 処理前のパラメータ一覧(記録用)
	std::wstring info;
	info += L"plugin=" + a.plugin + L"\nclass=" + pl.className () + L"\nin=" + a.in + L"\n";
	if (useSc) info += L"sc=" + a.sc + L"\n";
	wchar_t tmp[512];
	swprintf (tmp, 512, L"sampleRate=%d\nblock=%d\nmode=%ls\nlatency=%d\ncompensated=%d\nmainIn=%d\nsidechain=%d\nmainOut=%d\n",
	          in.sampleRate, block, a.offline ? L"offline" : L"realtime", lat, a.compensate ? 1 : 0, nin, nsc, nout);
	info += tmp;
	for (auto& s : a.sets) info += L"set=" + s + L"\n";
	if (ctrl)
	{
		info += L"\n[params_start]\n";
		printParams (ctrl, &info);
	}

	std::vector<std::vector<float>> ib (nin, std::vector<float> (block)), sb (nsc, std::vector<float> (block)),
	    ob (nout, std::vector<float> (block));
	std::vector<float*> ip, sp, op;
	for (auto& b : ib) ip.push_back (b.data ());
	for (auto& b : sb) sp.push_back (b.data ());
	for (auto& b : ob) op.push_back (b.data ());

	Wav out;
	out.sampleRate = in.sampleRate;
	out.ch.assign (nout, std::vector<float> (outLen, 0.f));

	// WAV のチャンネル → バスのチャンネル(数が同じならそのまま、モノラルへは平均、モノラルからは複製)
	auto fill = [] (const Wav& w, std::vector<std::vector<float>>& dst, size_t pos, int32 n) {
		const int wc = w.channels ();
		const size_t len = w.frames ();
		for (size_t c = 0; c < dst.size (); ++c)
			for (int32 i = 0; i < n; ++i)
			{
				size_t s = pos + i;
				float v = 0.f;
				if (s < len)
				{
					if (dst.size () == 1 && wc > 1)
					{
						for (int k = 0; k < wc; ++k) v += w.ch[k][s];
						v /= wc;
					}
					else
						v = w.ch[std::min<size_t> (c, wc - 1)][s];
				}
				dst[c][i] = v;
			}
	};

	struct LogRow
	{
		double t;
		ParamID id;
		double v;
		bool fromEdit;
	};
	std::vector<LogRow> rows;
	std::map<ParamID, double> last;
	ParamChanges inCh, outCh;
	pl.transfer ().clear ();
	size_t nextDot = 0;
	const size_t dotStep = std::max<size_t> (1, total / 50);
	say (L"処理中 ");
	for (size_t pos = 0; pos < total; pos += block)
	{
		int32 n = static_cast<int32> (std::min<size_t> (block, total - pos));
		fill (in, ib, pos, n);
		if (useSc) fill (sc, sb, pos, n);
		inCh.clear ();
		outCh.clear ();
		if (pos == 0)
			for (auto& p : pending)
			{
				int32 qi = 0, pi = 0;
				if (auto* q = inCh.addParameterData (p.id, qi)) q->addPoint (0, p.value, pi);
			}
		// 処理中にコントローラが performEdit したもの(自動化の書き込みなど)も記録して、プロセッサへ渡す
		{
			ParamChanges ed;
			pl.transfer ().drainTo (ed);
			for (int32 i = 0; i < ed.getParameterCount (); ++i)
			{
				auto* q = ed.getParameterData (i);
				for (int32 k = 0; k < q->getPointCount (); ++k)
				{
					int32 off = 0, qi = 0, pi = 0;
					ParamValue v = 0;
					q->getPoint (k, off, v);
					rows.push_back ({double (pos) / in.sampleRate, q->getParameterId (), v, true});
					if (auto* dq = inCh.addParameterData (q->getParameterId (), qi)) dq->addPoint (0, v, pi);
				}
			}
		}
		pl.process (ip.data (), useSc ? sp.data () : nullptr, op.data (), n, inCh, outCh);
		for (int32 i = 0; i < outCh.getParameterCount (); ++i)
		{
			auto* q = outCh.getParameterData (i);
			ParamID id = q->getParameterId ();
			for (int32 k = 0; k < q->getPointCount (); ++k)
			{
				int32 off = 0;
				ParamValue v = 0;
				if (q->getPoint (k, off, v) != kResultOk) continue;
				auto it = last.find (id);
				if (it == last.end () || it->second != v)
				{
					rows.push_back ({double (pos + off) / in.sampleRate, id, v, false});
					last[id] = v;
				}
				if (ctrl && k == q->getPointCount () - 1) ctrl->setParamNormalized (id, v);
			}
		}
		for (int32 c = 0; c < nout; ++c)
			for (int32 i = 0; i < n; ++i)
			{
				size_t s = pos + i;
				if (s >= shift && s - shift < outLen) out.ch[c][s - shift] = ob[c][i];
			}
		if ((pos / block) % 32 == 0) pumpMessages ();
		while (pos >= nextDot)
		{
			say (L".");
			nextDot += dotStep;
		}
	}
	say (L" 完了\n");
	pl.stop ();

	if (!writeWav (a.out, out, err)) return fail (err);
	say (L"出力: %ls\n", a.out.c_str ());

	// 出力パラメータの記録
	std::wstring logPath = a.log;
	if (logPath.empty ()) logPath = fs::path (a.out).replace_extension (L".params.csv").wstring ();
	{
		std::map<ParamID, std::wstring> titles;
		if (ctrl)
			for (auto& p : listParams (ctrl)) titles[p.id] = p.title;
		std::string csv = "time_s,source,param_id,title,normalized,display\n";
		const double shiftSec = a.compensate ? lat / double (in.sampleRate) : 0.0;
		for (auto& r : rows)
		{
			char line[1024];
			std::wstring disp = ctrl ? valueString (ctrl, r.id, r.v) : L"";
			for (auto& ch : disp)
				if (ch == L',') ch = L';';
			std::wstring t = titles[r.id];
			for (auto& ch : t)
				if (ch == L',') ch = L';';
			snprintf (line, sizeof (line), "%.6f,%s,%u,%s,%.8f,%s\n", r.t - shiftSec, r.fromEdit ? "edit" : "out", r.id,
			          toUtf8 (t).c_str (), r.v, toUtf8 (disp).c_str ());
			csv += line;
		}
		std::ofstream f (fs::path (logPath), std::ios::binary);
		f.write ("\xEF\xBB\xBF", 3);
		f << csv;
		say (L"記録: %ls (%d 行)\n", logPath.c_str (), static_cast<int> (rows.size ()));
	}
	if (ctrl)
	{
		info += L"\n[params_end]\n";
		printParams (ctrl, &info);
	}
	{
		std::ofstream f (fs::path (a.out).replace_extension (L".info.txt"), std::ios::binary);
		std::string u = toUtf8 (info);
		f.write ("\xEF\xBB\xBF", 3);
		f.write (u.data (), static_cast<std::streamsize> (u.size ()));
	}
	return 0;
}

//------------------------------------------------------------------------
int cmdStress (const Args& a)
{
	RenderPlugin pl;
	std::vector<PendingSet> pending;
	if (!openPlugin (pl, a, pending)) return 1;
	const StressResult r = runStress (pl, a.minutes, static_cast<uint32_t> (a.seed), a.editor);
	for (auto& p : r.problems) say (L"  問題: %ls\n", p.c_str ());
	say (L"%ls %ls(%.0f 分)%ls\n", r.problems.empty () ? L"合格" : L"不合格", pl.className ().c_str (), a.minutes, r.summary.c_str ());
	return r.problems.empty () ? 0 : 1;
}

} // namespace

int wmain (int argc, wchar_t** argv)
{
	SetProcessDpiAwarenessContext (DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
	OleInitialize (nullptr);
	Args a;
	std::wstring err;
	if (argc < 2 || !parseArgs (argc, argv, a, err))
	{
		if (!err.empty () && argc >= 2) fail (err);
		usage ();
		OleUninitialize ();
		return 2;
	}
	int r = 2;
	if (a.cmd == L"classes") r = cmdClasses (a);
	else if (a.cmd == L"params") r = cmdParams (a);
	else if (a.cmd == L"edit") r = cmdEdit (a);
	else if (a.cmd == L"render") r = cmdRender (a);
	else if (a.cmd == L"stress") r = cmdStress (a);
	else
	{
		fail (L"知らないコマンドです: " + a.cmd);
		usage ();
	}
	OleUninitialize ();
	return r;
}
