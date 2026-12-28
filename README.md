![MadoiVoice: 配信と歌のための VST3 プラグイン集](docs/images/banner.png)

# MadoiVoice

**配信・歌・ナレーションの声を整える、無料の VST3 プラグイン集です。全部で 27 個あります。**

ノイズを切る、サ行の刺さりを抑える、声の大きさをそろえる、響きを足す、ハモりを付ける。OBS Studio でも、音楽制作ソフト(DAW)でも使えます。

![MadoiBendEQ の画面。声の周波数を見ながら、線を曲げて音質を整える](docs/images/bendeq.png)

> **English:** 27 free VST3 plug-ins for voice, streaming and singing: EQ, compressor, gate, de-esser, reverb, pitch correction and more. Windows x64. The UI is in Japanese and English.
> Install them from [Releases](https://github.com/beautyplanets/madoi-voice/releases). To use them in OBS Studio, also install [MadoiTotemPole](https://github.com/beautyplanets/madoi-totempole).
> You are welcome to modify and redistribute the software under the license. The author does not take feature requests or provide individual support. If you run into trouble, try asking an AI assistant with this README and the source code.

## ご利用にあたって

- ソースコードを公開しています。改造や再配布は、ライセンスの範囲で自由に行っていただけます。
- 機能の追加や新しいプラグインの制作は、作者のペースで続けていきます。個別のご要望への対応は行っておりません。あらかじめご了承ください。
- 個別のサポートは行っておりません。お困りのときは、この README やソースコードを AI アシスタントに読み込ませて相談していただくと、解決の手がかりが得られます。

## 必要なもの

- Windows 10 / 11(64bit)
- VST3 を使えるソフト。**OBS Studio で使うなら [MadoiTotemPole](https://github.com/beautyplanets/madoi-totempole)(無料)も入れてください**。DAW なら、そのまま使えます

## はじめかた

> **はじめての人へ**: 入門書『初めての声作り』で、入れ方から声のおすすめ設定まで、画面の写真を見ながら進められます。[文章で読む](docs/guide/README.md) / [漫画で読む](docs/manga/README.md)

1. [Releases](https://github.com/beautyplanets/madoi-voice/releases) から `MadoiVoice-(バージョン)-setup.exe` をダウンロードします
2. OBS や DAW を閉じて、実行します。迷ったら「すべて」のままで大丈夫です
3. OBS や DAW でプラグインをスキャンします
   - OBS の場合は、[MadoiTotemPole の「はじめかた」](https://github.com/beautyplanets/madoi-totempole#はじめかた)の 2 から進めてください

> 「Windows によって PC が保護されました」と出たら、「詳細情報」→「実行」で進めます。署名をしていないソフトに出る警告です。

## 最初のおすすめ

マイクの声を整えるなら、まずこの 5 つを上から順に並べてみてください。

| 順番 | プラグイン | すること |
|---|---|---|
| 1 | [MadoiGate](plugins/Gate/README.md) | しゃべっていない間の雑音を小さくする |
| 2 | [MadoiBendEQ](plugins/BendEQ/README.md) | こもりを取る、声を前に出す |
| 3 | [MadoiDeEsser](plugins/DeEsser/README.md) | サ行の「シャッ」という刺さりを抑える |
| 4 | [MadoiComp](plugins/Comp/README.md) | 大きい声と小さい声の差を縮める |
| 5 | [MadoiMaximizer](plugins/Maximizer/README.md) | 急に大きな声を出しても、音割れしないようにする |

全部そろえなくても使えます。1 つ入れて、違いを聞きながら足していくのがおすすめです。MadoiDeEsser 以外の 4 つには、画面の左上に「プリセット」(設定の見本)があります。

| MadoiGate | MadoiComp |
|---|---|
| ![MadoiGate の画面](docs/images/gate.png) | ![MadoiComp の画面](docs/images/comp.png) |

## やりたいことから選ぶ

| やりたいこと | プラグイン |
|---|---|
| キーボードやファンの音を減らす | [MadoiGate](plugins/Gate/README.md)、[MadoiDenoise](plugins/Denoise/README.md) |
| 部屋の響きを減らす | [MadoiDeRev](plugins/DeRev/README.md) |
| 息の音、口の音、マイクの吹かれを抑える | [MadoiBreath](plugins/Breath/README.md)、[MadoiMouthClick](plugins/MouthClick/README.md)、[MadoiDePlosive](plugins/DePlosive/README.md) |
| 声の大きさを自動でそろえる | [MadoiComp](plugins/Comp/README.md)、[MadoiLeveler](plugins/Leveler/README.md) |
| しゃべっている間だけ BGM を下げる | [MadoiGate](plugins/Gate/README.md)(動作 = ダッキング) |
| 歌に響きを付ける | [MadoiReverb](plugins/Reverb/README.md)、[MadoiDelay](plugins/Delay/README.md) |
| 歌の音程を直す、ケロケロ声にする | [MadoiTune](plugins/Tune/README.md) |
| ハモりを付ける、声を重ねる | [MadoiHarmony](plugins/Harmony/README.md)、[MadoiDoubler](plugins/Doubler/README.md) |
| 声を変える | [MadoiVoiceChanger](plugins/VoiceChanger/README.md)、[MadoiShift](plugins/Shift/README.md) |
| レトロゲームの音を聞きやすくする | [MadoiRetro](plugins/Retro/README.md) |
| 配信の音量を測る | [MadoiLoudness](plugins/Loudness/README.md) |

## 全プラグイン一覧

名前を押すと、つまみの意味など詳しい説明が開きます。

| プラグイン | 内容 |
|---|---|
| [MadoiBendEQ](plugins/BendEQ/README.md) | スペクトル表示付きカーブ EQ(最小位相 FIR) |
| [MadoiDeEsser](plugins/DeEsser/README.md) | 歯擦音(サ行)の抑制。遅延なし(帯域だけ下げる / 全体を下げる) |
| [MadoiReverb](plugins/Reverb/README.md) | 部屋の大きさと距離で作るリバーブ(初期反射 + FDN)。歌っている間だけ響きを下げるダッキング付き(Delay と共通)。プリセット付き、遅延なし |
| [MadoiComp](plugins/Comp/README.md) | コンプレッサー(ソフトニー、Peak / RMS、パラレル、検出の低域カット)。プリセット付き、遅延なし |
| [MadoiMultiComp](plugins/MultiComp/README.md) | 3 バンドのマルチバンドコンプ(Linkwitz-Riley 4 次で分割)。プリセット付き、遅延なし |
| [MadoiMaximizer](plugins/Maximizer/README.md) | マキシマイザー(先読み 1.5ms のピークリミッター)。しきい値・天井・リリース、プリセット付き |
| [MadoiGate](plugins/Gate/README.md) | ゲート / ダッキング(サイドチェーン入力つき、キーのフィルタ、ヒステリシス・ホールド)。プリセット付き、遅延なし |
| [MadoiRetro](plugins/Retro/README.md) | PSG / FM 音源のゲーム音を聞きやすく(低音・耳あたり・温かみ・やわらかさ・広がり)。音源別プリセット付き、遅延なし |
| [MadoiLoudness](plugins/Loudness/README.md) | ラウドネスメーター(BS.1770-4 / EBU R128。短期・統合・LRA・トゥルーピーク、目標との差)。音は変えない |
| [MadoiVoiceChanger](plugins/VoiceChanger/README.md) | ボイスチェンジャー(WORLD でピッチとフォルマントを別々に。女声寄り)。遅延 約 285ms、WAV 変換用の VoiceChangerWav 付き |
| [MadoiLeveler](plugins/Leveler/README.md) | オートレベラー(声の大きさをゆっくり目標に寄せる、しゃべっていない間は保持、サイドチェーンの音楽に寄せる)。遅延なし |
| [MadoiDoubler](plugins/Doubler/README.md) | ダブラー(歌枠用。少し遅らせて音程をゆっくり揺らした声を 1〜4 本重ね、左右に広げる。音程を測らない方式)。元の声に遅延なし |
| [MadoiTune](plugins/Tune/README.md) | ピッチコレクター(歌枠用。キーとスケールの音へ寄せる、寄せる速さで自然〜ケロケロ。2 倍音が強い声向けのオクターブ誤り対策つき。キーは手動か AutoAdapt 連携)。遅延 約 11ms |
| [MadoiShift](plugins/Shift/README.md) | ピッチシフター(歌枠用のオクターバー・ハモり。±2 オクターブ、フォルマントは元のまま / 追従を選べる、元の声と混ぜられる)。遅延 約 22ms |
| [MadoiDenoise](plugins/Denoise/README.md) | ノイズ抑制(RNNoise。しゃべっている最中の雑音も抑える、抑える量で元の音を残せる、声らしさで閉じる無声ゲートつき)。遅延 20ms |
| [MadoiDelay](plugins/Delay/README.md) | ディレイ(エコー。ms か テンポ + 音符で間隔、ピンポン、繰り返すたびに削れる低域・高域、歌っている間に下げるダッキング(Reverb と共通)、テープ風の揺れ)。遅延なし |
| [MadoiExciter](plugins/Exciter/README.md) | エキサイター(声の 2〜7.5kHz から 2 倍・3 倍の倍音を作って足す、折り返しの雑音なし、歯擦音ガード、空気感のシェルフ)。遅延なし |
| [MadoiBreath](plugins/Breath/README.md) | ブレス(息の音)の抑制(声ではない・雑音らしい・声より小さい・80ms 以上続く所を下げる。サ行は外す、取り除いた音だけを聞ける)。遅延 約 96ms |
| [MadoiPitchMonitor](plugins/PitchMonitor/README.md) | 音高モニター(今の音名・周波数・セントのずれ、音高の流れ、スペクトルの強い山の音名と鍵盤表示、ドレミ表記)。音は変えない |
| [MadoiHarmony](plugins/Harmony/README.md) | ハーモナイザー(キーとスケールに合ったハモりを最大 2 声。3・4・5・6 度とオクターブの上下、左右と大きさ、人間らしさ。キーは手動か AutoAdapt 連携)。遅延 = 窓 10〜80ms |
| [MadoiChorus](plugins/Chorus/README.md) | コーラスとフランジャー(1〜3 声、左右のずれ、繰り返し、揺らした音の低域・高域カット)。遅延なし |
| [MadoiDePlosive](plugins/DePlosive/README.md) | 破裂音(パ・バの吹かれ)の低域だけをその瞬間だけ下げる(低域と声の帯域の比率と急な立ち上がりで判定、低い声では発動しない)。遅延 8ms(先読み) |
| [MadoiMouthClick](plugins/MouthClick/README.md) | 口のクリック音(チッ・ネチャッ)の区間だけを下げる(減衰のみ。静かな所だけ、直後に母音が来る子音は残す、回数の表示)。Talk(配信、遅延 10ms)/ Song(収録、遅延 40ms) |
| [MadoiResonance](plugins/Resonance/README.md) | 中高域(既定 1〜8kHz)で、その声のふだんの形より突き出した帯域だけを、出た瞬間だけ下げる(段階 1: 6 バンド。サ行・息・無音では止める)。遅延 = 先読み 0〜40ms |
| [MadoiDeRev](plugins/DeRev/README.md) | 部屋の響きを引く。Tail(声の後の残響を、減り方を見て弱める)と Box(低中域の箱鳴りが溜まったときだけ下げる)の 2 セクション。遅延 = 分析窓 2.6〜42.6ms |
| [MadoiAutoAdapt](plugins/AutoAdapt/README.md) | 伴奏(BGM)のソースに入れて曲のキー(主音 + メジャー / マイナー)を判定し、Tune / Harmony へ渡す(共有メモリ)。確信度がしきい値以上なら自動で適用、再判定・手動確定つき。音は加工しない(遅延 0) |
| [MadoiSaturator](plugins/Saturator/README.md) | 歌声全体を穏やかに飽和させて厚みと前に出る感じを作る(テープ / 真空管風 1 種類、量と Mix、自動ゲイン補償で音量は変えない、4 倍オーバーサンプリング)。遅延 48 サンプル(48kHz で 1ms) |

## 知っておくと便利なこと

- 入る場所は `C:\Program Files\Common Files\VST3\MadoiVoice\`(VST3 の標準フォルダ)
- アンインストールは、Windows の「設定」→「アプリ」→「MadoiVoice」から。自分で保存したプリセット(`%APPDATA%\MadoiProject`)は残る
- 入れるプラグインを変えたいときは、インストーラーをもう一度実行して選び直す

### 画面の言語

画面は日本語と英語で、普通は OBS の言語設定に合わせて自動で決まる。

<details>
<summary>詳しい決まり方</summary>

VST3 には「ホストの表示言語」を受け取る仕組みが無いので、プラグイン側で次の順に調べて決める(プロセスごとに 1 回。OBS も言語を変えると再起動が要るので、それに合わせている)。

1. 環境変数 `MADOI_UI_LANG`(`ja` なら日本語、`en` なら英語)。確認用
2. OBS Studio(`obs64.exe`)の中で動いているときは、OBS の設定ファイルの `[General] Language`。`ja-JP` なら日本語、それ以外は英語
   - OBS 31 以降は `%APPDATA%\obs-studio\user.ini`、それより前は `global.ini`
   - ポータブル版(`portable_mode` などのファイルがある、または `--portable` で起動)は、OBS のフォルダの `config\obs-studio\` の下
3. それ以外(OBS で言語が未設定、DAW など)は Windows の表示言語。日本語なら日本語、それ以外は英語

[MadoiHost](BUILDING.md#3-madoihost単体テスト用ホスト)(テスト用の exe)で開いたときは、MadoiHost の「Language」メニューの言語に従う(MadoiHost が 1 の環境変数を設定する)。

</details>

## 開発者向け

ビルドのしかたとソースの構成は [BUILDING.md](BUILDING.md) にあります。

## ライセンス

MadoiVoice は [MIT License](LICENSE)(Copyright (c) 2026 Madoi Mihoshi)。含まれるソフトウェアのライセンス文は [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt) にまとめてある。

入門書と漫画版『初めての声作り』(`docs/guide`、`docs/manga`)の文章・画像・キャラクターは、MIT License の対象外(© 2026 美星まどい / Madoi Mihoshi)。リンクでの紹介は自由。

- VST3 SDK: MIT License(`external\vst3sdk\LICENSE.txt`)
- WORLD: 修正 BSD ライセンス(`external\world\LICENSE.txt`)
- RNNoise: BSD ライセンス(`external\rnnoise\COPYING`)

各プラグインの方式と参照元は、それぞれの README と、処理の中心になるヘッダの先頭に書いてある。

## 商標

OBS Studio は OBS Project の商標、VST は Steinberg Media Technologies GmbH の商標です。本製品は各社・各団体と提携・承認関係にありません。
そのほかの製品名は、各社の商標または登録商標です。
