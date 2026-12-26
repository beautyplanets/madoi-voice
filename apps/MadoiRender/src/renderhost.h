// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
// MadoiRender: VST3 プラグインの読み込み(クラスを名前で選ぶ。1 ファイルに多数入っているものに対応)
//   サイドチェーン(Aux 入力バス)とモノラル / ステレオの切り替えに対応
#pragma once

#include "hostobjects.h"

#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <windows.h>
#include <string>
#include <vector>

namespace MadoiRender {

using namespace Steinberg;
using namespace Steinberg::Vst;
using MadoiHost::HostFrame;
using MadoiHost::ParamChanges;
using MadoiHost::ParamTransfer;

struct ClassEntry
{
	std::wstring name;
	std::wstring subCategories;
	std::wstring vendor;
	std::wstring version;
	TUID cid {};
};

struct BusDesc
{
	std::wstring name;
	int32 channels = 0;
	bool aux = false;
};

class RenderPlugin
{
public:
	RenderPlugin ();
	~RenderPlugin ();

	// path: バンドル(フォルダ)か、中の .vst3 ファイル
	bool openModule (const std::wstring& path, std::wstring& err);
	std::vector<ClassEntry> classes () const; // オーディオエフェクトのクラス
	// query: クラス名(完全一致を優先、なければ部分一致が 1 個だけのとき)。空なら最初のクラス
	bool create (const std::wstring& query, std::wstring& err);
	void close ();

	const std::wstring& className () const { return className_; }
	std::vector<BusDesc> inputBuses () const;
	std::vector<BusDesc> outputBuses () const;

	// wantChannels: 入力 WAV のチャンネル数(1 か 2)。useSidechain: Aux 入力を使う
	bool configure (int32 wantChannels, bool useSidechain, std::wstring& err);
	int32 mainInChannels () const { return inCh_.empty () ? 0 : inCh_[mainIn_]; }
	int32 scChannels () const { return scIn_ >= 0 ? inCh_[scIn_] : 0; }
	int32 mainOutChannels () const { return outCh_.empty () ? 0 : outCh_[mainOut_]; }
	bool hasSidechainBus () const { return scIn_ >= 0; }

	bool start (double sampleRate, int32 maxBlock, ProcessModes mode, std::wstring& err);
	void stop ();
	bool started () const { return started_; }

	// mainIn: mainInChannels() 本、sc: scChannels() 本(使わないなら nullptr)、out: mainOutChannels() 本
	void process (float* const* mainIn, float* const* sc, float* const* out, int32 numSamples, ParamChanges& inChanges,
	              ParamChanges& outChanges);

	std::vector<char> saveState ();
	bool loadState (const std::vector<char>& data);

	IEditController* controller () const { return controller_; }
	HostFrame& frame () { return frame_; }
	ParamTransfer& transfer () { return transfer_; }
	int32 latency () const;
	uint32 tailSamples () const;

private:
	HMODULE module_ = nullptr;
	IPluginFactory* factory_ = nullptr;
	IComponent* component_ = nullptr;
	IAudioProcessor* processor_ = nullptr;
	IEditController* controller_ = nullptr;
	IConnectionPoint* compCP_ = nullptr;
	IConnectionPoint* ctrlCP_ = nullptr;
	bool singleComponent_ = false;
	bool started_ = false;
	MadoiHost::HostApplication* hostApp_ = nullptr;
	HostFrame frame_;
	ParamTransfer transfer_;
	ProcessContext context_ {};
	ProcessModes mode_ = kRealtime;
	std::wstring className_;

	// バスの構成(configure で決まる)
	std::vector<int32> inCh_, outCh_;
	int32 mainIn_ = 0, scIn_ = -1, mainOut_ = 0;
	bool scActive_ = false;
	int32 maxBlock_ = 0;
	std::vector<std::vector<float>> scratch_; // 使わないバス用の無音
	std::vector<std::vector<float*>> inPtrs_, outPtrs_;
	std::vector<AudioBusBuffers> inBufs_, outBufs_;
};

std::wstring widen (const char* s);
std::wstring fromTChar (const TChar* s);
std::string toUtf8 (const std::wstring& w);

} // namespace MadoiRender
