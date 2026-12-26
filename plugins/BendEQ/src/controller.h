// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "controllerbase.h"
#include "curve.h"

#include <string>
#include <vector>

namespace BendEQ {

using namespace Madoi;

class Controller : public Madoi::ControllerBase
{
public:
	static Steinberg::FUnknown* createInstance (void*)
	{
		return static_cast<Steinberg::Vst::IEditController*> (new Controller ());
	}

	Steinberg::tresult PLUGIN_API initialize (Steinberg::FUnknown* context) override;
	Steinberg::tresult PLUGIN_API setComponentState (Steinberg::IBStream* state) override;
	Steinberg::IPlugView* PLUGIN_API createView (Steinberg::FIDString name) override;

	//--- EQ カーブ(GUI スレッドから使う)。変更は Processor にも送る ---
	// 使用中(A または B)のカーブ
	const Curve& curve () const { return set_.current (); }
	void setCurve (const Curve& c);

	// A/B
	int activeSlot () const { return set_.active; }
	void setActiveSlot (int slot);
	void copyActiveToOther (); // 使用中のカーブをもう片方に写す

	// 最後に選んだプリセットの名前(A/B それぞれ。画面側の状態としてプロジェクトに保存する)
	const std::wstring& presetName () const { return presetName_[set_.active]; }
	// kind: 組み込みならその番号、フラットなら PresetLabel::kDefault、それ以外は kNamed
	// プリセットを選んだ・保存したときに呼ぶ(その時点のカーブを覚え、そこから変えたら名前の後ろに「+」を出す)
	void setPresetName (const std::wstring& name, int kind = Madoi::PresetLabel::kNamed);
	// 画面に出す名前(使用中の側。プリセットからカーブを変えていれば後ろに「+」)
	std::wstring presetDisplayName () const
	{
		return decoratePresetName (presetName_[set_.active], presetModified (set_.active));
	}
	bool presetModified (int slot) const
	{
		return presetSticky_[slot] || !(set_.curves[slot] == presetCurve_[slot]);
	}
	static const wchar_t* flatName ();

	// プリセット名の保存と復元(ControllerBase の getState / setState から呼ばれる)
	std::vector<Madoi::PresetLabel> presetLabels () const override;
	void restorePresetLabels (const std::vector<Madoi::PresetLabel>& labels) override;

	// 元に戻す / やり直し。編集を始める直前に pushUndo を呼ぶ(A/B 両方と使用中の側を丸ごと記録)
	void pushUndo ();
	bool undo ();
	bool redo ();
	bool canUndo () const { return !undo_.empty (); }
	bool canRedo () const { return !redo_.empty (); }

private:
	void applySet (const CurveSet& s); // 内容を入れ替えて Processor に送る
	void sendCurves ();

	static constexpr size_t kMaxUndo = 200;

	CurveSet set_;
	std::wstring presetName_[2] = {flatName (), flatName ()};
	int presetKind_[2] = {Madoi::PresetLabel::kDefault, Madoi::PresetLabel::kDefault};
	Curve presetCurve_[2];                // プリセットを選んだときのカーブ(「+」の判定用)
	bool presetSticky_[2] = {false, false}; // 元のカーブが分からないが、変えてあったことは分かっている(読み込み時)
	std::vector<CurveSet> undo_;
	std::vector<CurveSet> redo_;
};

} // namespace BendEQ
