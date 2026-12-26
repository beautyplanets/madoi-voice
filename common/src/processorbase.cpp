// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "processorbase.h"

#include "pluginterfaces/vst/ivstmessage.h"

#include <windows.h>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace Madoi {

ProcessorBase::ProcessorBase () = default;

ProcessorBase::~ProcessorBase ()
{
	if (shared_)
	{
		shared_->release ();
		shared_ = nullptr;
	}
}

tresult PLUGIN_API ProcessorBase::initialize (FUnknown* context)
{
	tresult result = AudioEffect::initialize (context);
	if (result != kResultOk)
		return result;

	addAudioInput (STR16 ("Input"), SpeakerArr::kStereo);
	addAudioOutput (STR16 ("Output"), SpeakerArr::kStereo);

	if (!shared_)
		shared_ = SharedState::create ();
	return kResultOk;
}

tresult PLUGIN_API ProcessorBase::terminate ()
{
	if (shared_)
	{
		shared_->release ();
		shared_ = nullptr;
	}
	return AudioEffect::terminate ();
}

tresult PLUGIN_API ProcessorBase::connect (IConnectionPoint* other)
{
	tresult result = AudioEffect::connect (other);
	if (result == kResultTrue)
		sendSharedState ();
	return result;
}

// 共有オブジェクトのポインタを Controller に渡す。念のためプロセス ID も渡し、受け側で一致を確認する。
void ProcessorBase::sendSharedState ()
{
	if (!shared_)
		return;
	IPtr<IMessage> msg = owned (allocateMessage ());
	if (!msg)
		return;
	msg->setMessageID (kMsgShared);
	IAttributeList* attrs = msg->getAttributes ();
	if (!attrs)
		return;
	attrs->setInt (kAttrPtr, static_cast<int64> (reinterpret_cast<intptr_t> (shared_)));
	attrs->setInt (kAttrPid, static_cast<int64> (GetCurrentProcessId ()));
	sendMessage (msg);
}

tresult PLUGIN_API ProcessorBase::setBusArrangements (SpeakerArrangement* inputs, int32 numIns,
                                                      SpeakerArrangement* outputs, int32 numOuts)
{
	// 入出力 1 本ずつ、同じ構成(モノラル or ステレオ)だけ受け付ける
	if (numIns == 1 && numOuts == 1 && inputs[0] == outputs[0] &&
	    (inputs[0] == SpeakerArr::kMono || inputs[0] == SpeakerArr::kStereo))
	{
		return AudioEffect::setBusArrangements (inputs, numIns, outputs, numOuts);
	}
	return kResultFalse;
}

tresult PLUGIN_API ProcessorBase::canProcessSampleSize (int32 symbolicSampleSize)
{
	if (symbolicSampleSize == kSample32 || symbolicSampleSize == kSample64)
		return kResultTrue;
	return kResultFalse;
}

tresult PLUGIN_API ProcessorBase::setupProcessing (ProcessSetup& setup)
{
	if (shared_ && setup.sampleRate > 0.0)
		shared_->sampleRate.store (setup.sampleRate);
	return AudioEffect::setupProcessing (setup);
}

tresult PLUGIN_API ProcessorBase::setActive (TBool state)
{
	if (state)
		gainCur_ = std::pow (10.0, gainDb_.load () / 20.0);
	return AudioEffect::setActive (state);
}

//------------------------------------------------------------------------------
// 画面側の状態を自分の状態の末尾に入れる
//  形式: 'MDUL' 長さ(int32) バイト列(中身は ControllerBase の画面側の状態と同じ)
//------------------------------------------------------------------------------
void ProcessorBase::writeUiTail (Steinberg::IBStreamer& s)
{
	if (!shared_)
		return;
	const std::string bytes = shared_->uiState ();
	if (bytes.empty ())
		return;
	s.writeInt32 (kUiTailMagic);
	s.writeInt32 (static_cast<Steinberg::int32> (bytes.size ()));
	s.writeRaw (bytes.data (), static_cast<Steinberg::int32> (bytes.size ()));
}

void ProcessorBase::readUiTail (Steinberg::IBStreamer& s)
{
	std::string bytes;
	if (readUiTailBytes (s, bytes) && shared_)
		shared_->setUiState (bytes);
}

bool readUiTailBytes (Steinberg::IBStreamer& s, std::string& out)
{
	Steinberg::int32 magic = 0, size = 0;
	if (!s.readInt32 (magic) || magic != kUiTailMagic || !s.readInt32 (size) || size <= 0 || size > kUiTailMaxBytes)
		return false;
	out.resize (static_cast<size_t> (size));
	return s.readRaw (&out[0], size) == size;
}

} // namespace Madoi
