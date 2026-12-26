// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
// MadoiRender stress: 長時間の使用に代わる自動テスト
//   作った声と意地悪な音を、設定・ブロックの長さ・サンプルレートを変えながら通し、壊れていないかを確かめる。
//   待たずに処理するので、1 時間分の音も数分で終わる。乱数の種が同じなら、毎回同じ内容になる
#include "stress.h"

#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"

#include <windows.h>
#include <psapi.h>

#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cwchar>
#include <cstring>
#include <random>
#include <thread>

namespace MadoiRender {

namespace {

constexpr int32 kMaxBlock = 1024;  // OBS が 1 回に渡す長さ
constexpr int kSessions = 6;       // 全体をこの数に分け、止めて・保存して・読み直して・始め直す
constexpr double kRates[kSessions] = {48000.0, 44100.0, 96000.0, 48000.0, 44100.0, 48000.0};
constexpr double kPi = 3.14159265358979323846;

double toDb (double power) { return 10.0 * std::log10 (power + 1e-24); }

//------------------------------------------------------------------------
// このスレッドが実際に計算していた時間(秒)。
// 時計で測ると、別のプログラムや画面の描画に CPU を取られていた時間まで入り、処理の重さが分からない
class Clock
{
public:
	Clock ()
	{
		LARGE_INTEGER f, a, b;
		QueryPerformanceFrequency (&f);
		tick_ = 1.0 / static_cast<double> (f.QuadPart);
		QueryPerformanceCounter (&a);
		const unsigned long long c = __rdtsc ();
		Sleep (100);
		QueryPerformanceCounter (&b);
		cycle_ = static_cast<double> (b.QuadPart - a.QuadPart) * tick_ / static_cast<double> (__rdtsc () - c);
		// Wine では使えないので、時計で代用する
		wall_ = GetProcAddress (GetModuleHandleW (L"ntdll.dll"), "wine_get_version") != nullptr;
	}
	double now () const
	{
		ULONG64 c = 0;
		if (!wall_ && QueryThreadCycleTime (GetCurrentThread (), &c)) return static_cast<double> (c) * cycle_;
		LARGE_INTEGER q;
		QueryPerformanceCounter (&q);
		return static_cast<double> (q.QuadPart) * tick_;
	}

private:
	double tick_ = 0.0, cycle_ = 0.0;
	bool wall_ = false;
};

//------------------------------------------------------------------------
// テスト用の音。数秒ごとに種類が変わる
class Source
{
public:
	Source (double sr, uint32_t seed) : sr_ (sr), rng_ (seed) { setupFormants (); }

	float next ()
	{
		if (left_-- <= 0) choose ();
		switch (kind_)
		{
		case kVoice: return static_cast<float> (voice () * gain_);
		case kLoud: return static_cast<float> (std::clamp (voice () * 8.0, -1.0, 1.0));
		case kSilence: return 0.f;
		case kRoom: return static_cast<float> (0.001 * noise ());
		case kNoise: return static_cast<float> (noise ());
		case kDc: return 1.f;
		case kTiny: return static_cast<float> (1e-39 * noise ()); // 非正規化数(処理が急に重くならないか)
		case kPops: return (rng_ () % 4000 == 0) ? 1.f : static_cast<float> (voice () * 0.3);
		}
		return 0.f;
	}
	void force (bool voiceOnly)
	{
		kind_ = voiceOnly ? kVoice : kSilence;
		gain_ = 1.0;
		left_ = INT64_MAX;
	}
	void release () { left_ = 0; }

private:
	enum Kind { kVoice, kLoud, kSilence, kRoom, kNoise, kDc, kTiny, kPops };

	double uni () { return rng_ () * (1.0 / 4294967296.0); }
	double noise () { return 2.0 * uni () - 1.0; }
	void choose ()
	{
		static const Kind table[20] = {kVoice, kVoice, kVoice, kVoice, kVoice, kVoice, kVoice, kVoice, kVoice, kLoud,
		                               kLoud, kSilence, kSilence, kSilence, kRoom, kRoom, kNoise, kDc, kTiny, kPops};
		kind_ = table[rng_ () % 20];
		const double sec = kind_ == kNoise || kind_ == kDc ? 0.2 + uni () : 0.5 + 5.0 * uni ();
		left_ = static_cast<int64_t> (sec * sr_);
		gain_ = std::pow (10.0, -1.5 * uni ());
		target_ = 90.0 * std::pow (2.0, 2.8 * uni ());
	}
	void setupFormants ()
	{
		const double f[3] = {700.0, 1200.0, 2700.0};
		for (int i = 0; i < 3; ++i)
		{
			const double r = std::exp (-kPi * 100.0 / sr_);
			a1_[i] = 2.0 * r * std::cos (2.0 * kPi * f[i] / sr_);
			a2_[i] = -r * r;
			b_[i] = (1.0 - r) * 2.0;
		}
	}
	// 声のもと: 脈 + 息に共鳴をかけたもの。ビブラートと、音の切り替わりつき
	double voice ()
	{
		f0_ += (target_ - f0_) * (30.0 / sr_);
		vib_ += 5.5 / sr_;
		if (vib_ >= 1.0)
		{
			vib_ -= 1.0;
			if (rng_ () % 4 == 0) target_ = 90.0 * std::pow (2.0, 2.8 * uni ());
		}
		phase_ += f0_ * (1.0 + 0.02 * std::sin (2.0 * kPi * vib_)) / sr_;
		double x = 0.03 * noise ();
		if (phase_ >= 1.0)
		{
			phase_ -= 1.0;
			x += std::sqrt (sr_ / f0_);
		}
		double y = 0.0;
		for (int i = 0; i < 3; ++i)
		{
			const double o = b_[i] * x + a1_[i] * z1_[i] + a2_[i] * z2_[i];
			z2_[i] = z1_[i];
			z1_[i] = o;
			y += o;
		}
		return std::clamp (y * 0.25, -1.0, 1.0);
	}

	double sr_;
	std::mt19937 rng_;
	Kind kind_ = kVoice;
	int64_t left_ = 0;
	double gain_ = 1.0, target_ = 200.0, f0_ = 200.0, vib_ = 0.0, phase_ = 0.0;
	double a1_[3] {}, a2_[3] {}, b_[3] {}, z1_[3] {}, z2_[3] {};
};

struct Param
{
	ParamID id;
	int32 steps;
	double def;
	bool bypass;
};

struct Stats
{
	int64_t badSamples = 0;
	double peak = 0.0;
	int64_t samples = 0;
	// 1024 サンプルごとの、処理にかかった時間 ÷ 音の長さ(0.1% 刻み、200% まで)。OBS で使うレート(48kHz まで)だけ数える
	std::vector<int64_t> hist = std::vector<int64_t> (2001, 0);
	double loadSum = 0.0, loadMax = 0.0;
	int64_t windows = 0;

	double percentile (double q) const
	{
		int64_t need = static_cast<int64_t> (std::ceil (q * windows)), sum = 0;
		for (size_t i = 0; i < hist.size (); ++i)
			if ((sum += hist[i]) >= need) return static_cast<double> (i) / 10.0;
		return 200.0;
	}
};

//------------------------------------------------------------------------
class Runner
{
public:
	Runner (RenderPlugin& pl, const std::vector<Param>& ps, double sr, bool inPlace, uint32_t seed, Stats& st)
	: pl_ (pl), params_ (ps), sr_ (sr), src_ (sr, seed), rng_ (seed ^ 0x5bd1e995u), st_ (st)
	{
		const int32 ni = pl.mainInChannels (), ns = pl.scChannels (), no = pl.mainOutChannels ();
		in_.assign (ni, std::vector<float> (kMaxBlock));
		sc_.assign (ns, std::vector<float> (kMaxBlock));
		out_.assign (no, std::vector<float> (kMaxBlock));
		for (auto& b : in_) ip_.push_back (b.data ());
		for (auto& b : sc_) sp_.push_back (b.data ());
		for (int32 c = 0; c < no; ++c) op_.push_back (inPlace && c < ni ? in_[c].data () : out_[c].data ());
	}

	// 設定を変えながら seconds 秒分
	void torture (double seconds)
	{
		const int64_t end = static_cast<int64_t> (seconds * sr_);
		int64_t nextChange = 0;
		for (int64_t pos = 0; pos < end;)
		{
			if (pos >= nextChange)
			{
				nextChange = pos + static_cast<int64_t> ((0.3 + 3.0 * uni ()) * sr_);
				if (rng_ () % 5 == 0)
					sendDefaults ();
				else
					for (uint32_t k = 1 + rng_ () % 3; k > 0 && !params_.empty (); --k) randomParam ();
			}
			pos += block (pickSize ());
		}
	}
	// 初期値に戻す。bypass はバイパスの値
	void sendDefaults (bool bypass = false)
	{
		int sent = 0;
		for (auto& p : params_)
		{
			if (++sent > 60) // 1 回に渡せる数に限りがある
			{
				block (64);
				sent = 1;
			}
			set (p.id, 0, p.bypass && bypass ? 1.0 : p.def);
		}
	}
	// すべての設定を変え、渡した値を返す
	std::vector<std::pair<ParamID, double>> scramble ()
	{
		std::vector<std::pair<ParamID, double>> v;
		for (auto& p : params_)
		{
			double x = uni ();
			if (p.steps > 0) x = std::floor (x * (p.steps + 1)) / p.steps;
			if (v.size () % 60 == 59) block (64);
			set (p.id, 0, x);
			v.push_back ({p.id, x});
		}
		block (64);
		return v;
	}
	void run (double seconds, bool voiceOnly)
	{
		src_.force (voiceOnly);
		for (int64_t left = static_cast<int64_t> (seconds * sr_); left > 0;) left -= block (static_cast<int32> (std::min<int64_t> (left, kMaxBlock)));
	}
	// 出力の大きさ(dB)
	double level (double seconds)
	{
		sum_ = 0.0;
		count_ = 0;
		run (seconds, false);
		return toDb (sum_ / std::max<int64_t> (1, count_));
	}
	// バイパス中の出力と、報告された遅延だけ遅らせた入力との差(dB)
	double bypassDifference (double seconds, int32 latency)
	{
		inLog_.clear ();
		outLog_.clear ();
		log_ = true;
		run (seconds, true);
		log_ = false;
		double e = 0.0, x = 0.0;
		for (size_t i = latency; i < outLog_.size (); ++i)
		{
			const double a = inLog_[i - latency], d = outLog_[i] - a;
			x += a * a;
			e += d * d;
		}
		return toDb (e) - toDb (x);
	}

private:
	double uni () { return rng_ () * (1.0 / 4294967296.0); }
	void set (ParamID id, int32 offset, double v)
	{
		int32 qi = 0, pi = 0;
		if (auto* q = ch_.addParameterData (id, qi)) q->addPoint (offset, v, pi);
	}
	void randomParam ()
	{
		const Param& p = params_[rng_ () % params_.size ()];
		const uint32_t how = rng_ () % 10;
		double v = how == 0 ? 0.0 : how == 1 ? 1.0 : uni ();
		if (p.steps > 0) v = std::floor (std::min (0.999999, v) * (p.steps + 1)) / p.steps;
		set (p.id, 0, v);
	}
	int32 pickSize ()
	{
		switch (rng_ () % 20)
		{
		case 0: return 64;
		case 1: return 1 + static_cast<int32> (rng_ () % kMaxBlock);
		case 2: return rng_ () % 5 ? 256 : 0; // 0 は、設定だけを渡す呼び出し
		case 3:
		case 4: return 480;
		case 5: return 512;
		default: return kMaxBlock;
		}
	}
	int32 block (int32 n)
	{
		for (int32 i = 0; i < n; ++i)
		{
			const float x = src_.next ();
			for (auto* c : ip_) c[i] = x;
			for (auto* c : sp_) c[i] = x * 0.5f;
			if (log_) inLog_.push_back (x);
		}
		outCh_.clear ();
		pl_.transfer ().drainTo (ch_);
		const double start = clock_.now ();
		pl_.process (ip_.data (), sp_.empty () ? nullptr : sp_.data (), op_.data (), n, ch_, outCh_);
		winTime_ += clock_.now () - start;
		ch_.clear ();
		winSamples_ += n;
		if (winSamples_ >= kMaxBlock && sr_ > 48000.0)
		{
			winTime_ = 0.0;
			winSamples_ = 0;
		}
		if (winSamples_ >= kMaxBlock)
		{
			const double load = 100.0 * winTime_ / (winSamples_ / sr_);
			++st_.hist[std::min<size_t> (st_.hist.size () - 1, static_cast<size_t> (load * 10.0))];
			st_.loadSum += load;
			st_.loadMax = std::max (st_.loadMax, load);
			++st_.windows;
			winTime_ = 0.0;
			winSamples_ = 0;
		}
		for (auto* c : op_)
			for (int32 i = 0; i < n; ++i)
			{
				const float y = c[i];
				if (!std::isfinite (y))
				{
					++st_.badSamples;
					continue;
				}
				st_.peak = std::max (st_.peak, std::fabs (static_cast<double> (y)));
				sum_ += static_cast<double> (y) * y;
			}
		count_ += static_cast<int64_t> (n) * static_cast<int64_t> (op_.size ());
		if (log_) outLog_.insert (outLog_.end (), op_[0], op_[0] + n);
		st_.samples += n;
		return n;
	}

	RenderPlugin& pl_;
	const std::vector<Param>& params_;
	double sr_;
	Source src_;
	std::mt19937 rng_;
	Stats& st_;
	std::vector<std::vector<float>> in_, sc_, out_;
	std::vector<float*> ip_, sp_, op_;
	ParamChanges ch_, outCh_;
	Clock clock_;
	double winTime_ = 0.0, sum_ = 0.0;
	int32 winSamples_ = 0;
	int64_t count_ = 0;
	bool log_ = false;
	std::vector<float> inLog_, outLog_;
};

//------------------------------------------------------------------------
// 処理している間、画面を何度も開け閉めする
class Editor
{
public:
	explicit Editor (RenderPlugin& pl) : pl_ (pl) {}
	~Editor () { close (); }

	bool open ()
	{
		static const wchar_t* cls = L"MadoiRenderStress";
		WNDCLASSW wc {};
		wc.lpfnWndProc = DefWindowProcW;
		wc.hInstance = GetModuleHandleW (nullptr);
		wc.lpszClassName = cls;
		RegisterClassW (&wc);
		view_ = pl_.controller () ? pl_.controller ()->createView (ViewType::kEditor) : nullptr;
		if (!view_) return false;
		ViewRect r;
		view_->getSize (&r);
		wnd_ = CreateWindowExW (0, cls, L"stress", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, r.getWidth () + 40, r.getHeight () + 60,
		                        nullptr, nullptr, wc.hInstance, nullptr);
		view_->setFrame (&pl_.frame ());
		attached_ = wnd_ && view_->attached (wnd_, kPlatformTypeHWND) == kResultOk;
		if (!attached_) close ();
		return attached_;
	}
	void close ()
	{
		if (view_)
		{
			if (attached_) view_->removed ();
			view_->setFrame (nullptr);
			view_->release ();
			view_ = nullptr;
		}
		attached_ = false;
		if (wnd_) DestroyWindow (wnd_);
		wnd_ = nullptr;
	}
	bool isOpen () const { return attached_; }

private:
	RenderPlugin& pl_;
	IPlugView* view_ = nullptr;
	HWND wnd_ = nullptr;
	bool attached_ = false;
};

void pump ()
{
	// 描画が追いつかないと終わらないので、時間で区切る
	const ULONGLONG until = GetTickCount64 () + 100;
	MSG m;
	while (GetTickCount64 () < until && PeekMessageW (&m, nullptr, 0, 0, PM_REMOVE))
	{
		TranslateMessage (&m);
		DispatchMessageW (&m);
	}
}

double privateMb ()
{
	PROCESS_MEMORY_COUNTERS_EX m {};
	m.cb = sizeof (m);
	K32GetProcessMemoryInfo (GetCurrentProcess (), reinterpret_cast<PROCESS_MEMORY_COUNTERS*> (&m), sizeof (m));
	return m.PrivateUsage / 1048576.0;
}

std::wstring text (const wchar_t* fmt, ...)
{
	wchar_t b[512];
	va_list ap;
	va_start (ap, fmt);
	vswprintf (b, 512, fmt, ap);
	va_end (ap);
	return b;
}

} // namespace

//------------------------------------------------------------------------
StressResult runStress (RenderPlugin& pl, double minutes, uint32_t seed, bool withEditor)
{
	StressResult res;
	auto bad = [&res] (const std::wstring& s) { res.problems.push_back (s); };
	auto* c = pl.controller ();
	std::vector<Param> params;
	for (int32 i = 0; c && i < c->getParameterCount (); ++i)
	{
		ParameterInfo pi {};
		if (c->getParameterInfo (i, pi) != kResultOk || (pi.flags & ParameterInfo::kIsReadOnly)) continue;
		params.push_back ({pi.id, pi.stepCount, pi.defaultNormalizedValue, (pi.flags & ParameterInfo::kIsBypass) != 0});
	}
	std::wstring err;
	if (!pl.configure (2, pl.hasSidechainBus (), err))
	{
		bad (err);
		return res;
	}

	Stats st;
	double mem[kSessions] {};
	double worstNull = -300.0, worstTail = -300.0;
	int opened = 0;
	const double per = std::max (5.0, minutes * 60.0 / kSessions);
	for (int s = 0; s < kSessions; ++s)
	{
		if (!pl.start (kRates[s], kMaxBlock, kRealtime, err))
		{
			bad (text (L"%.0f Hz で始められない: ", kRates[s]) + err);
			return res;
		}
		Runner run (pl, params, kRates[s], (s & 1) != 0, seed + s, st);
		std::atomic<bool> done {false};
		std::vector<std::pair<ParamID, double>> sent;
		std::thread audio ([&] {
			run.torture (per);
			// 荒い使い方の後で、初期値に戻せば元どおりに動くか
			run.sendDefaults ();
			run.run (3.0, true);
			run.run (8.0, false);
			worstTail = std::max (worstTail, run.level (1.0));
			run.sendDefaults (true);
			run.run (3.0, true);
			worstNull = std::max (worstNull, run.bypassDifference (2.0, pl.latency ()));
			sent = run.scramble ();
			done = true;
		});
		{
			Editor ed (pl);
			ULONGLONG next = 0;
			while (!done)
			{
				pump ();
				if (withEditor && GetTickCount64 () >= next)
				{
					next = GetTickCount64 () + 700;
					if (ed.isOpen ()) ed.close ();
					else if (ed.open ()) ++opened;
				}
				Sleep (withEditor ? 5 : 20);
			}
			audio.join ();
		}
		pl.stop ();
		// 保存した設定を読み直しても、同じ設定になるか
		if (!pl.loadState (pl.saveState ())) bad (L"保存した設定を読み込めない");
		for (auto& [id, v] : sent)
		{
			const double now = c ? c->getParamNormalized (id) : v;
			if (std::fabs (now - v) > 1e-4) bad (text (L"%d 回目: 設定 #%u が、保存して読み直すと変わる(%.4f → %.4f)", s + 1, id, v, now));
		}
		mem[s] = privateMb ();
	}

	const double avg = st.loadSum / std::max<int64_t> (1, st.windows), p999 = st.percentile (0.999);
	const double grow = mem[5] - mem[3]; // 同じ 48kHz どうし。始めのうちは増えて当たり前なので見ない
	if (st.badSamples) bad (text (L"数値として壊れた出力が %lld 個", static_cast<long long> (st.badSamples)));
	if (st.peak > 1000.0) bad (text (L"出力が大きすぎる(%.0f)", st.peak));
	if (p999 >= 80.0) bad (text (L"処理が間に合わないおそれ(99.9%% の点で実時間の %.1f%%)", p999));
	if (grow > 8.0) bad (text (L"メモリが増え続けている(+%.1f MB)", grow));
	if (worstTail > -60.0) bad (text (L"無音にしても音が残る(%.0f dB)", worstTail));
	if (worstNull > -80.0) bad (text (L"バイパスの音が、報告した遅延だけ遅らせた元の音と違う(差 %.0f dB)", worstNull));
	if (withEditor && c && !opened) bad (L"画面を開けない");
	res.summary = text (L"負荷 平均 %.1f%% / 99.9%%点 %.1f%% / 最大 %.0f%%、最大値 %.1f、メモリ %+.1f MB、残り %.0f dB、バイパス差 %.0f dB、画面 %d 回",
	                    avg, p999, st.loadMax, st.peak, grow, worstTail, worstNull, opened);
	return res;
}

} // namespace MadoiRender
