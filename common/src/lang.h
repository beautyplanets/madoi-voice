// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

//------------------------------------------------------------------------------
// 画面の言語(日本語 / 英語)
//
// 決め方(最初に呼ばれたときに 1 回だけ決め、以後は同じ):
//  1. 環境変数 MADOI_UI_LANG が "ja" / "en" ならそれに従う(動作確認用)
//  2. OBS Studio(obs64.exe)の中で動いているときは、OBS の言語設定に従う
//     (user.ini → 古い版の global.ini の [General] Language。ポータブル版は OBS の config フォルダ)
//     OBS 側で言語を設定していなければ 3 へ
//  3. Windows の表示言語
// 日本語なら日本語、それ以外はすべて英語。
// OBS は言語を変えると再起動が必要なので、プロセスの間は固定でよい。
//------------------------------------------------------------------------------
namespace Madoi {

bool uiJapanese ();

// 画面の言語に合う方を返す(どちらも文字列リテラルなど、寿命の長いものを渡すこと)
inline const wchar_t* tr (const wchar_t* ja, const wchar_t* en)
{
	return uiJapanese () ? ja : en;
}

} // namespace Madoi
