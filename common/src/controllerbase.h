// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

#include "base/source/fstreamer.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "sharedstate.h"
#include "util.h"

#include <initializer_list>
#include <string>
#include <vector>

namespace Madoi {

//------------------------------------------------------------------------------
// 全プラグイン共通の画面・パラメータ部の土台
//  - Processor から共有オブジェクト(SharedState)を受け取る
//  - 出力ゲインのパラメータと、画面のノブからの編集
//  - 画面の設定(プラグインを開いている間だけ保持)
//------------------------------------------------------------------------------
// 画面に出しているプリセット名(ホストのプロジェクトに、画面側の状態として保存する)
struct PresetLabel
{
	static constexpr int kDefault = -2; // 初期値(読み込み時の言語で名前を出し直す)
	static constexpr int kNamed = -1;   // name をそのまま出す(ユーザープリセットのファイル名など)
	int kind = kDefault;                // 0 以上: 組み込みプリセットの番号(読み込み時の言語で名前を出し直す)
	std::wstring name;
	// 版 2 から: プリセットを選んだ(保存した)ときのパラメータの値(正規化)。
	// 今の値と比べて、プリセットからいじったかどうか(名前の後ろの「+」)を決める
	std::vector<double> snapshot;
	bool modified = false; // パラメータ以外で比べるプラグイン(MadoiBendEQ のカーブ)用
};

class ControllerBase : public Steinberg::Vst::EditController
{
public:
	// 画面側の状態(プリセット名)。ホストがプロジェクトと一緒に保存する
	Steinberg::tresult PLUGIN_API getState (Steinberg::IBStream* state) override;
	Steinberg::tresult PLUGIN_API setState (Steinberg::IBStream* state) override;

	Steinberg::tresult PLUGIN_API terminate () override;
	Steinberg::tresult PLUGIN_API notify (Steinberg::Vst::IMessage* message) override;

	// Processor から受け取った共有オブジェクト(まだ届いていなければ nullptr)。GUI スレッドから使う。
	SharedState* shared () const { return shared_; }

	// 出力ゲイン(ドラッグの開始・途中・終了でホストに編集を知らせる)
	double outputGainDb () const;
	void beginGainEdit ();
	void setGainDb (double db);
	void endGainEdit ();

	// プリセットを選んだあとにパラメータをいじったか(名前の後ろに「+」を付ける)
	bool presetParamsModified () const;
	std::wstring decoratePresetName (const std::wstring& name, bool modified) const
	{
		return modified ? name + L"+" : name;
	}

	// クリップ表示を 5 秒で自動的に消すか(false ならクリックするまで点灯したまま)
	bool clipAutoClear () const { return clipAutoClear_; }
	void setClipAutoClear (bool on) { clipAutoClear_ = on; }

protected:
	// initialize の中で呼ぶ: 出力ゲインのパラメータを登録する
	void addOutputGainParameter (Steinberg::Vst::ParamID id);
	// ホストに「状態が変わった」ことを知らせる(プロジェクトの未保存マークなど)
	void markDirty ();

	// プリセット名の保存と復元(プリセットのあるプラグインが実装する。A/B があれば 2 つ)
	virtual std::vector<PresetLabel> presetLabels () const { return {}; }
	virtual void restorePresetLabels (const std::vector<PresetLabel>& /*labels*/) {}

	// プリセットに含まれるパラメータを登録する(initialize の最後に呼ぶ。この時点の値 = 初期値を覚える)
	void setPresetParams (Steinberg::Vst::ParamID first, Steinberg::Vst::ParamID end,
	                      std::initializer_list<Steinberg::Vst::ParamID> exclude = {});
	// プリセットを選んだ・保存したときに呼ぶ: 今の値を覚え、Processor にも画面側の状態を渡す
	void presetChanged ();
	// presetLabels / restorePresetLabels の中で使う
	void fillPresetSnapshot (PresetLabel& l) const { l.snapshot = snapshot_; }
	void restorePresetSnapshot (const PresetLabel& l);
	// 画面側の状態を Processor に渡す(Processor が自分の状態の末尾に入れて保存する)
	void publishUiState ();
	// setComponentState の最後に呼ぶ: Processor の状態の末尾に画面側の状態があれば、プリセット名を戻す
	void restoreUiStateFromComponent (Steinberg::IBStreamer& s);

private:
	void setShared (SharedState* s);
	std::string serializeUiState () const;
	void parseUiState (const std::string& bytes);
	std::vector<Steinberg::Vst::ParamID> presetParams_;
	std::vector<double> snapshot_;

	SharedState* shared_ = nullptr;
	Steinberg::Vst::ParamID gainParam_ = 0xFFFFFFFF;
	bool clipAutoClear_ = true;
};

} // namespace Madoi
