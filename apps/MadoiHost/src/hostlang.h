// Copyright (c) 2026 Madoi Mihoshi
// MIT License。詳細は LICENSE 参照
#pragma once

// MadoiHost の画面の言語(「言語」メニューで切り替える。初期は英語)
namespace MadoiHost {

inline bool gJapanese = false;

inline const wchar_t* tr (const wchar_t* ja, const wchar_t* en) { return gJapanese ? ja : en; }

} // namespace MadoiHost
