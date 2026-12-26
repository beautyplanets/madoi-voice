// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
// MadoiHost: ホスト側で用意する VST3 のオブジェクト群
// (IHostApplication / IMessage / IAttributeList / IBStream / IParameterChanges / IComponentHandler / IPlugFrame)
#pragma once

#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstattributes.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivsthostapplication.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"

#include <atomic>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace MadoiHost {

using namespace Steinberg;
using namespace Steinberg::Vst;

// 参照カウントの共通部分
#define MH_REFCOUNT                                                               \
	uint32 PLUGIN_API addRef () override { return ++ref_; }                       \
	uint32 PLUGIN_API release () override                                         \
	{                                                                             \
		uint32 r = --ref_;                                                        \
		if (r == 0)                                                               \
			delete this;                                                          \
		return r;                                                                 \
	}                                                                             \
	std::atomic<uint32> ref_ {1};

//------------------------------------------------------------------------
class AttributeList final : public IAttributeList
{
public:
	tresult PLUGIN_API setInt (AttrID id, int64 value) override;
	tresult PLUGIN_API getInt (AttrID id, int64& value) override;
	tresult PLUGIN_API setFloat (AttrID id, double value) override;
	tresult PLUGIN_API getFloat (AttrID id, double& value) override;
	tresult PLUGIN_API setString (AttrID id, const TChar* string) override;
	tresult PLUGIN_API getString (AttrID id, TChar* string, uint32 sizeInBytes) override;
	tresult PLUGIN_API setBinary (AttrID id, const void* data, uint32 sizeInBytes) override;
	tresult PLUGIN_API getBinary (AttrID id, const void*& data, uint32& sizeInBytes) override;

	tresult PLUGIN_API queryInterface (const TUID _iid, void** obj) override;
	MH_REFCOUNT

private:
	std::map<std::string, int64> ints_;
	std::map<std::string, double> floats_;
	std::map<std::string, std::u16string> strings_;
	std::map<std::string, std::vector<char>> binaries_;
};

//------------------------------------------------------------------------
class Message final : public IMessage
{
public:
	Message ();
	~Message ();
	FIDString PLUGIN_API getMessageID () override { return id_.c_str (); }
	void PLUGIN_API setMessageID (FIDString id) override { id_ = id ? id : ""; }
	IAttributeList* PLUGIN_API getAttributes () override { return attrs_; }

	tresult PLUGIN_API queryInterface (const TUID _iid, void** obj) override;
	MH_REFCOUNT

private:
	std::string id_;
	AttributeList* attrs_;
};

//------------------------------------------------------------------------
class HostApplication final : public IHostApplication
{
public:
	tresult PLUGIN_API getName (String128 name) override;
	tresult PLUGIN_API createInstance (TUID cid, TUID _iid, void** obj) override;

	tresult PLUGIN_API queryInterface (const TUID _iid, void** obj) override;
	MH_REFCOUNT
};

//------------------------------------------------------------------------
// メモリ上のストリーム(状態の保存・読み込み用)
class MemoryStream final : public IBStream
{
public:
	MemoryStream () = default;
	explicit MemoryStream (std::vector<char> data) : data_ (std::move (data)) {}

	tresult PLUGIN_API read (void* buffer, int32 numBytes, int32* numBytesRead) override;
	tresult PLUGIN_API write (void* buffer, int32 numBytes, int32* numBytesWritten) override;
	tresult PLUGIN_API seek (int64 pos, int32 mode, int64* result) override;
	tresult PLUGIN_API tell (int64* pos) override;

	tresult PLUGIN_API queryInterface (const TUID _iid, void** obj) override;
	MH_REFCOUNT

	const std::vector<char>& data () const { return data_; }
	void rewind () { pos_ = 0; }

private:
	std::vector<char> data_;
	int64 pos_ = 0;
};

//------------------------------------------------------------------------
// 1 ブロック分のパラメータ変更(音声スレッドだけが触る。メモリ確保はしない)
class ParamQueue : public IParamValueQueue
{
public:
	ParamID PLUGIN_API getParameterId () override { return id_; }
	int32 PLUGIN_API getPointCount () override { return count_; }
	tresult PLUGIN_API getPoint (int32 index, int32& sampleOffset, ParamValue& value) override;
	tresult PLUGIN_API addPoint (int32 sampleOffset, ParamValue value, int32& index) override;

	tresult PLUGIN_API queryInterface (const TUID _iid, void** obj) override;
	uint32 PLUGIN_API addRef () override { return 1; }
	uint32 PLUGIN_API release () override { return 1; }

	void reset (ParamID id) { id_ = id; count_ = 0; }

private:
	static constexpr int32 kMaxPoints = 16;
	ParamID id_ = 0;
	int32 count_ = 0;
	int32 offsets_[kMaxPoints] {};
	ParamValue values_[kMaxPoints] {};
};

class ParamChanges : public IParameterChanges
{
public:
	int32 PLUGIN_API getParameterCount () override { return count_; }
	IParamValueQueue* PLUGIN_API getParameterData (int32 index) override;
	IParamValueQueue* PLUGIN_API addParameterData (const ParamID& id, int32& index) override;

	tresult PLUGIN_API queryInterface (const TUID _iid, void** obj) override;
	uint32 PLUGIN_API addRef () override { return 1; }
	uint32 PLUGIN_API release () override { return 1; }

	void clear () { count_ = 0; }

private:
	static constexpr int32 kMaxParams = 64;
	ParamQueue queues_[kMaxParams];
	int32 count_ = 0;
};

//------------------------------------------------------------------------
// 画面からのパラメータ変更を音声スレッドへ渡す(ロックフリーの SPSC)
class ParamTransfer
{
public:
	void push (ParamID id, ParamValue value);       // GUI スレッド
	void drainTo (ParamChanges& changes);           // 音声スレッド
	void clear () { read_ = write_.load (); }

private:
	static constexpr uint32 kSize = 1024;
	struct Item { ParamID id; ParamValue value; };
	Item items_[kSize];
	std::atomic<uint32> write_ {0};
	std::atomic<uint32> read_ {0};
};

//------------------------------------------------------------------------
// IComponentHandler + IPlugFrame をまとめて実装(本体のウィンドウ側へ通知する)
class HostFrame : public IComponentHandler, public IPlugFrame
{
public:
	tresult PLUGIN_API beginEdit (ParamID) override { return kResultOk; }
	tresult PLUGIN_API performEdit (ParamID id, ParamValue valueNormalized) override;
	tresult PLUGIN_API endEdit (ParamID) override { return kResultOk; }
	tresult PLUGIN_API restartComponent (int32 flags) override;
	tresult PLUGIN_API resizeView (IPlugView* view, ViewRect* newSize) override;

	tresult PLUGIN_API queryInterface (const TUID _iid, void** obj) override;
	uint32 PLUGIN_API addRef () override { return 1; }
	uint32 PLUGIN_API release () override { return 1; }

	ParamTransfer* transfer = nullptr;
	std::function<bool (IPlugView*, ViewRect*)> onResize;
	std::function<void (int32)> onRestart;
	std::atomic<bool> dirty {false};
};

} // namespace MadoiHost
