// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#include "controller.h"
#include "editorview.h"
#include "plugids.h"
#include "presets.h"
#include "lang.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstmessage.h"

#include <windows.h>
#include <cstring>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace BendEQ {

tresult PLUGIN_API Controller::initialize (FUnknown* context)
{
	tresult result = ControllerBase::initialize (context);
	if (result != kResultOk)
		return result;

	parameters.addParameter (STR16 ("Bypass"), nullptr, 1, 0,
	                         ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass, kParamBypass);

	addOutputGainParameter (kParamOutputGain);
	return kResultOk;
}

tresult PLUGIN_API Controller::setComponentState (IBStream* state)
{
	if (!state)
		return kResultFalse;
	IBStreamer streamer (state, kLittleEndian);
	int32 version = 0;
	if (!streamer.readInt32 (version))
		return kResultFalse;
	int8 bypass = 0;
	if (streamer.readInt8 (bypass))
		setParamNormalized (kParamBypass, bypass ? 1.0 : 0.0);
	CurveSet cs;
	if (version >= 2)
		readCurve (streamer, cs.curves[0], version);
	double gainDb = 0.0;
	if (version >= 3)
		streamer.readDouble (gainDb);
	setParamNormalized (kParamOutputGain, gainDbToNormalized (gainDb));
	int8 active = 0;
	if (version >= 4 && streamer.readInt8 (active) && readCurve (streamer, cs.curves[1], version))
		cs.active = active ? 1 : 0;
	else
		cs.curves[1] = cs.curves[0]; // 古い版: B は A と同じにしておく
	set_ = cs;
	// プリセット名は画面側の状態(setState)で後から届く。届かない古いプロジェクト用に、
	// 平らなら「フラット」、それ以外は名前なしにしておく
	for (int i = 0; i < 2; ++i)
	{
		const bool flat = set_.curves[i] == Curve ();
		presetName_[i] = flat ? std::wstring (flatName ()) : std::wstring (Madoi::tr (L"名前なし", L"Untitled"));
		presetKind_[i] = flat ? PresetLabel::kDefault : PresetLabel::kNamed;
		presetCurve_[i] = set_.curves[i];
		presetSticky_[i] = false;
	}
	// 読み込んだ状態に「元に戻す」で戻られると混乱するので、履歴は消す
	undo_.clear ();
	redo_.clear ();
	restoreUiStateFromComponent (streamer); // 末尾にプリセット名があれば戻す
	return kResultOk;
}

IPlugView* PLUGIN_API Controller::createView (FIDString name)
{
	if (name && std::strcmp (name, ViewType::kEditor) == 0)
		return new EditorView (this);
	return nullptr;
}


void Controller::setCurve (const Curve& c)
{
	if (c == set_.current ())
		return;
	set_.curves[set_.active] = c;
	sendCurves ();
	publishUiState (); // 「+」の有無が変わるので、保存用の名前も新しくする
	markDirty ();
}

const wchar_t* Controller::flatName ()
{
	return Madoi::tr (L"フラット", L"Flat");
}

std::vector<PresetLabel> Controller::presetLabels () const
{
	std::vector<PresetLabel> out (2);
	for (int i = 0; i < 2; ++i)
	{
		out[i].kind = presetKind_[i];
		out[i].name = presetName_[i];
		out[i].modified = presetModified (i);
	}
	return out;
}

void Controller::restorePresetLabels (const std::vector<PresetLabel>& labels)
{
	const auto& builtins = builtinPresets ();
	for (size_t i = 0; i < labels.size () && i < 2; ++i)
	{
		const PresetLabel& l = labels[i];
		if (l.kind >= 0 && static_cast<size_t> (l.kind) < builtins.size ())
		{
			presetKind_[i] = l.kind;
			presetName_[i] = builtins[static_cast<size_t> (l.kind)].name;
		}
		else if (l.kind == PresetLabel::kNamed && !l.name.empty ())
		{
			presetKind_[i] = PresetLabel::kNamed;
			presetName_[i] = l.name;
		}
		else
		{
			presetKind_[i] = PresetLabel::kDefault;
			presetName_[i] = flatName ();
		}
		// 「+」の判定に使う元のカーブ: 変えていなければ今のカーブ、組み込みならそのカーブ、
		// 初期値ならフラット。ユーザープリセットから変えていた場合は元が分からないので「+」を出したままにする
		presetSticky_[i] = false;
		if (!l.modified)
			presetCurve_[i] = set_.curves[i];
		else if (presetKind_[i] >= 0)
			presetCurve_[i] = builtins[static_cast<size_t> (presetKind_[i])].curve;
		else if (presetKind_[i] == PresetLabel::kDefault)
			presetCurve_[i] = Curve ();
		else
			presetSticky_[i] = true;
	}
}

void Controller::setPresetName (const std::wstring& name, int kind)
{
	presetName_[set_.active] = name;
	presetKind_[set_.active] = kind;
	presetCurve_[set_.active] = set_.current ();
	presetSticky_[set_.active] = false;
	publishUiState ();
	markDirty ();
}

void Controller::setActiveSlot (int slot)
{
	slot = slot ? 1 : 0;
	if (slot == set_.active)
		return;
	set_.active = slot;
	sendCurves ();
	markDirty ();
}

void Controller::copyActiveToOther ()
{
	const int other = 1 - set_.active;
	presetName_[other] = presetName_[set_.active];
	presetKind_[other] = presetKind_[set_.active];
	presetCurve_[other] = presetCurve_[set_.active];
	presetSticky_[other] = presetSticky_[set_.active];
	publishUiState ();
	if (set_.curves[other] == set_.current ())
		return;
	pushUndo ();
	set_.curves[other] = set_.current ();
	markDirty (); // 使用中のカーブは変わらないので Processor に送る必要はないが、保存用に送っておく
	sendCurves ();
}

void Controller::pushUndo ()
{
	if (!undo_.empty () && undo_.back () == set_)
		return;
	undo_.push_back (set_);
	if (undo_.size () > kMaxUndo)
		undo_.erase (undo_.begin ());
	redo_.clear ();
}

bool Controller::undo ()
{
	// 何も変えなかった編集(クリックしただけ等)の記録は飛ばす
	while (!undo_.empty () && undo_.back () == set_)
		undo_.pop_back ();
	if (undo_.empty ())
		return false;
	redo_.push_back (set_);
	const CurveSet s = undo_.back ();
	undo_.pop_back ();
	applySet (s);
	return true;
}

bool Controller::redo ()
{
	while (!redo_.empty () && redo_.back () == set_)
		redo_.pop_back ();
	if (redo_.empty ())
		return false;
	undo_.push_back (set_);
	const CurveSet s = redo_.back ();
	redo_.pop_back ();
	applySet (s);
	return true;
}

void Controller::applySet (const CurveSet& s)
{
	set_ = s;
	sendCurves ();
	publishUiState (); // 「+」の有無が変わるので、保存用の名前も新しくする
	markDirty ();
}

void Controller::sendCurves ()
{
	IPtr<IMessage> msg = owned (allocateMessage ());
	if (!msg)
		return;
	msg->setMessageID (kMsgCurve);
	IAttributeList* attrs = msg->getAttributes ();
	if (!attrs)
		return;
	const std::vector<double> a = set_.curves[0].serialize ();
	const std::vector<double> b = set_.curves[1].serialize ();
	attrs->setBinary (kAttrCurveA, a.data (), static_cast<uint32> (a.size () * sizeof (double)));
	attrs->setBinary (kAttrCurveB, b.data (), static_cast<uint32> (b.size () * sizeof (double)));
	attrs->setInt (kAttrActive, set_.active);
	sendMessage (msg);
}







} // namespace BendEQ
