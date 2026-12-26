// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
// MadoiHost: VST3 プラグイン 1 個の読み込み・接続・処理
#pragma once

#include "hostobjects.h"

#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"

#include <windows.h>
#include <string>
#include <vector>

namespace MadoiHost {

class PluginInstance
{
public:
	PluginInstance ();
	~PluginInstance ();

	// path: バンドル(フォルダ)か、中の .vst3 ファイル。失敗したら err に理由を入れて false
	bool load (const std::wstring& path, std::wstring& err);
	void unload ();
	bool loaded () const { return component_ != nullptr; }

	// 処理の開始・停止(音声が止まっている状態で呼ぶ)
	bool start (double sampleRate, int32 maxBlock, std::wstring& err);
	void stop ();
	bool started () const { return started_; }

	// 音声スレッドから。in/out はステレオ 2 本ずつ
	void process (float* const* in, float* const* out, int32 numSamples);

	// 状態(プロセッサとコントローラの両方)
	std::vector<char> saveState ();
	bool loadState (const std::vector<char>& data);

	IEditController* controller () const { return controller_; }
	HostFrame& frame () { return frame_; }
	const std::wstring& name () const { return name_; }
	const std::wstring& path () const { return path_; }
	int32 latency () const;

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
	HostApplication* hostApp_ = nullptr;
	HostFrame frame_;
	ParamTransfer transfer_;
	ParamChanges inChanges_, outChanges_;
	ProcessContext context_ {};
	double sampleRate_ = 48000.0;
	std::wstring name_, path_;
};

} // namespace MadoiHost
