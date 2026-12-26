# MadoiVoice のビルド(開発者向け)

使うだけなら、ビルドは要らない。[README](README.md) の「はじめかた」を参照。

- ビルド環境: Visual Studio 2022(v143)、x64 のみ
- VST3 SDK 3.8.1(MIT ライセンス)の必要部分を `external\vst3sdk` に同梱。別途ダウンロードは不要
- GUI は VSTGUI を使わず、Direct2D / DirectWrite で自前描画
- `/utf-8` は使っていない。自前ソースは BOM 付き UTF-8、SDK は ASCII のみ
- ランタイムは静的リンク(/MT)。配布先に VC++ 再頒布パッケージが無くても動く
- 画面の言語は日本語 / 英語。OBS Studio の言語設定に合わせる([README](README.md#画面の言語))
- 配色は美星まどいの髪色(ピンク = 赤紫、メッシュの青・緑)で全プラグイン共通。メーターの琥珀・赤とクリップの赤は警告の色として別に残している
- `tools\link-vst3-folder.cmd` でリンクを作ってある開発用の PC では、同じプラグインが二重に見える。先に `link-vst3-folder.cmd remove` でリンクを消す

プラグインのほかに、次のツールがある。

| ツール | 内容 |
|---|---|
| [MadoiHost](#3-madoihost単体テスト用ホスト) | テスト用の簡易ホスト(exe)。OBS が無い PC でも試せる |
| [MadoiRender](apps/MadoiRender/README.md) | VST3 で WAV をオフライン処理するコマンドラインツール(プラグインの測定用。出力パラメータを CSV に記録) |

## 1. 置き場所

どこに置いてもよい。`Paths.props` はリポジトリからの相対パスで動くので、そのままビルドできる。

## 2. ビルド

1. `MadoiVoice.sln` を開く
2. 構成を `Release | x64` にする
3. ソリューションのビルド(MadoiCommon → 各プラグインの順に自動でビルドされる。MadoiHost も一緒にできる)

できあがるもの(VST3 のバンドル形式):

```
dist\Release\MadoiBendEQ.vst3\Contents\x86_64-win\MadoiBendEQ.vst3
dist\Release\(他のプラグイン).vst3\...
```

- 中間ファイルは `build\` に出る。`build\` と `dist\` は消してもリビルドで元に戻る
- ホストがプラグインを読み込んでいる間は DLL がロックされるため、コピーに失敗して警告が出る(ビルド自体は成功扱い)。ホストを閉じてからリビルドする

### インストーラーを作る

[Inno Setup](https://jrsoftware.org/isinfo.php) 6.7 以降を入れて(`winget install JRSoftware.InnoSetup`)、`tools\make-installer.cmd` を実行する。
Release のビルドからまとめて行い、`build\installer\` に exe ができる(`dist\` は触らないので、OBS を起動したままでもよい)。
GitHub では、`v0.1.0` のようなタグを push すると、同じものを自動で作って下書きのリリースに載せる(`.github\workflows\build.yml`)。

## 3. MadoiHost(単体テスト用ホスト)

OBS や DAW が無くても、プラグインを鳴らして画面を触れる小さなホスト。ソリューションのビルドで一緒にできる。

```
build\bin\x64\Release\MadoiHost.exe   (Debug 版は build\bin\x64\Debug\)
```

- 入力: 無音 / マイク(既定の録音デバイス)/ WAV ファイルのループ →「Input(入力)」メニュー
- 出力: 既定の再生デバイス(WASAPI 共有モード、バッファ 10ms)。サンプルレートはデバイスの設定に従う
- 「Plug-in(プラグイン)」メニューに `dist\Release` と `dist\Debug` のプラグインが並ぶ。`.vst3` や `.wav` をウィンドウにドロップしてもよい
- タイトルバーに サンプルレート / ブロック長 / プラグインの遅延 / DSP 負荷 を表示
- 画面の言語: 「Language」メニューで English / 日本語 を選ぶ(初期は英語)。開いているプラグインは、読み込み直して同じ言語にする
- 終了時にプラグインの状態を保存し、次回同じプラグインを開くと復元する(`%APPDATA%\MadoiProject\MadoiHost\`)
- マイクを使うときはヘッドホンで(スピーカーだとハウリングする)。`Ctrl+M` で出力をミュート

| 操作 | 内容 |
|---|---|
| Ctrl+O | プラグインを開く(バンドル内の `Contents\x86_64-win\*.vst3` を選ぶ) |
| Ctrl+W | プラグインを閉じる。**読み込んだままだと DLL がロックされてビルドでコピーできない**ので、ビルド前に閉じる |
| Ctrl+R | 最後に開いたプラグインを読み込み直す(状態は引き継ぐ) |
| Ctrl+M | 出力のミュート |

### F5 でのデバッグ

`Paths.props` の `DEBUG_HOST_EXE`(OBS)が見つからない PC では、プラグインのプロジェクトで F5 を押すと MadoiHost が起動し、そのプラグインを自動で開く。
OBS がある PC でも MadoiHost を使いたいときは、`Paths.user.props` で `DEBUG_HOST_EXE` を `$(MADOI_HOST_EXE)` にする。

## 4. ホストから見えるようにする

### MadoiTotemPole

スキャン対象フォルダに、このリポジトリの `dist\Release` を追加してスキャンする(フォルダ内の全プラグインが見える)。

### DAW など(標準の VST3 フォルダしか見ないホスト)

`tools\link-vst3-folder.cmd` を実行する(管理者権限を求められる)。
`dist\Release` にある各 `.vst3` について、`C:\Program Files\Common Files\VST3\` にジャンクションを作る。以後はビルドするだけで最新版が見える。
新しいプラグインを足したら、もう一度実行する。

```
tools\link-vst3-folder.cmd          … Release 版を指す
tools\link-vst3-folder.cmd debug    … Debug 版を指す
tools\link-vst3-folder.cmd remove   … リンクを消す
```

### デバッグ

起動したいプラグインのプロジェクトを「スタートアップ プロジェクトに設定」して、`Debug | x64` で F5 を押すと、`Paths.props` の `DEBUG_HOST_EXE`(既定は標準の場所の OBS Studio。無ければ同梱の MadoiHost)が起動してアタッチされる。
Debug 版は `dist\Debug` にできるので、ホスト側のスキャン対象をそちらに向けておく。
PC によってホストの場所が違うときは、`Paths.user.props` を作って上書きする(Git には入れない)。

```xml
<!-- Paths.user.props の例 -->
<Project xmlns="http://schemas.microsoft.com/developer/msbuild/2003">
  <PropertyGroup>
    <DEBUG_HOST_EXE>C:\Program Files\(ホストのフォルダ)\host.exe</DEBUG_HOST_EXE>
  </PropertyGroup>
</Project>
```

## 5. 構成

```
MadoiVoice.sln
Paths.props         パスの設定(VST3 SDK、出力先、デバッグ用ホスト)
Common.props        全プロジェクト共通のコンパイル設定
Plugin.props        プラグイン用(リンク設定、バンドル作成)
common\             MadoiCommon(静的ライブラリ。全プラグインで共有)
  src\
    processorbase.*   Processor の土台(入出力バス、共有オブジェクト、出力ゲイン、メーター)
    controllerbase.*  Controller の土台(共有オブジェクトの受け取り、出力ゲイン)
    sharedstate.h     Processor → Controller の共有オブジェクト
    samplering.h      ロックフリーのリングバッファ、ピーク値
    analyzer.* fft.*  スペクトル解析
    convolver.*       分割畳み込み
    d2dview.*         Direct2D の子ウィンドウ(エディタ画面の土台)
    spectrumplot.*    スペクトル表示(周波数軸・目盛り・凡例)
    widgets.*         ノブ・ボタン・出力パネル(ゲイン + L/R メーター)
    theme.h           配色(全プラグイン共通)
    lang.*            画面の言語(日本語 / 英語)の判定と Madoi::tr
    util.*            周波数・音名の表示と入力、dB 変換
plugins\
  BendEQ\           各プラグイン(src\ と .vcxproj)
apps\
  MadoiHost\        テスト用ホスト(exe)
external\vst3sdk\   VST3 SDK 3.8.1 の必要部分(取得元とコミットは UPSTREAM.txt)
external\world\     WORLD(音声の分析合成)の必要部分。MadoiVoiceChanger が使う(取得元とコミットは UPSTREAM.txt)
external\rnnoise\   RNNoise(ノイズ抑制、BSD)v0.1.1。MadoiDenoise が使う(取得元と変更点は UPSTREAM.txt)
research\           調整に使った測定・聞き比べの素材(声の録音を含むため、公開リポジトリには入れていない)
installer\          インストーラー(Inno Setup)
tools\              補助スクリプト
```

### 新しいプラグインを足すとき

1. `plugins\<名前>\` に `src\` と `.vcxproj` を作る(MadoiBendEQ のものを写して、GUID・TargetName・ソース一覧を変える)
2. `Common.props` と `Plugin.props` を Import し、MadoiCommon を参照に追加する
3. ソリューションに追加する
4. `plugids.h` のクラス ID は新しく作る(他のプラグインと重複させない)
5. `installer\MadoiVoice.iss` に足す(ファイルの先頭に説明がある)

## 6. プリセット名の保存

画面に出ているプリセット名は、Controller の getState / setState(画面側の状態)でホストのプロジェクトに保存する(共通部分は `ControllerBase`)。組み込みプリセットは番号で残すので、日本語の OBS で保存して英語の OBS で開いても、その言語の名前で出る。ユーザープリセットはファイル名をそのまま残す。
