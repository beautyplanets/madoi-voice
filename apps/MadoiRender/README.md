# MadoiRender(オフライン処理ツール)

VST3 プラグインで WAV を処理して WAV に書き出すコマンドラインツールです。
プラグインの動きを、実験データとして取るために作りました。
MadoiVoice のプラグインの確認にも使えます。

- 1 つのファイルに多数のプラグインが入っているものは `--class` で選ぶ
- サイドチェーン(Aux 入力)に別の WAV を入れられる
- プラグインが出す出力パラメータ(メーター・フェーダーなど)の変化を CSV に書く。
- プラグインの遅延の分は詰めて、入力と時刻をそろえる
- 出力は 32bit 浮動小数の WAV(0dBFS を超えても切れない)

ビルド: `MadoiVoice.sln` の MadoiRender を Release | x64 で。できるのは `build\bin\x64\Release\MadoiRender.exe`。

## 使い方

```
MadoiRender classes <plugin>
MadoiRender params  <plugin> [--class 名前] [--state ファイル] [--set 名前=値]...
MadoiRender edit    <plugin> [--class 名前] [--state ファイル] --save ファイル [--sr 48000]
MadoiRender render  <plugin> [--class 名前] [--state ファイル] [--set 名前=値]...
                    --in 入力.wav [--sc サイドチェーン.wav] --out 出力.wav [--log 出力.csv]
                    [--block 512] [--offline] [--no-compensate] [--tail 秒]
```

| コマンド | 内容 |
|---|---|
| classes | ファイルに入っているエフェクトの一覧 |
| params | パラメータの一覧(ID・名前・今の値・選べる値)。バスの構成も出る |
| edit | プラグインの画面を開く。閉じると状態を `--save` のファイルに保存する |
| render | WAV を処理する |

- `<plugin>` はバンドル(フォルダ)でも、中の `.vst3` ファイルでもよい
- `--class` は大文字小文字を区別しない。完全に同じ名前がなければ、部分一致が 1 個だけのときにそれを使う
- `--set` の値は、プラグインの表示どおりの文字か数値(`"Target=-18"`、`"Attack=Fast"`)。
  `n:0.25` と書くと正規化値(0〜1)。名前の代わりに `#ID` も使える
- `--state` は edit で保存したファイル(MadoiHost の `%APPDATA%\MadoiProject\MadoiHost\*.state` も読める)。
  `--set` は `--state` の後に当たる
- `--offline` を付けると、オフライン処理モード(kOffline)で呼ぶ。既定はリアルタイムモード(速さは関係なく、できるだけ速く処理する)
- 入力がステレオでプラグインがモノラルなら平均、逆なら複製して渡す

## 自動テスト(stress)

長時間使っても壊れないかを、待たずに確かめる。1 時間分の音も数分で終わる(MadoiVoiceChanger は 20 分ほど)。

```
MadoiRender stress <plugin> [--minutes 60] [--seed 1] [--editor]
```

作った声・大声・無音・雑音・直流などを、設定と 1 回の処理の長さを変えながら通す。途中で 5 回、止めて、設定を保存し、読み直して、
サンプルレートを変えて始め直す。`--editor` を付けると、処理している間に画面を何度も開け閉めする。次をすべて満たせば合格(終了コード 0)。

- 数値として壊れた音を出さない。音が大きくなり過ぎない
- 処理が間に合う(1024 サンプルごとの処理時間の 99.9% が、音の長さの 80% 未満。44.1 / 48kHz で、
  プラグインが実際に計算していた時間を測る)
- メモリが増え続けない
- 初期値に戻して無音にすると、音が残らない
- バイパスすると、報告した遅延だけ遅れた元の音と同じになる
- 保存した設定を読み直すと、同じ設定になる

GitHub のビルドでは、全プラグインを 1 点 3 分で毎回試す。手動で実行するときは長さを変えられる(`stress_minutes`)。

## 出力されるもの

| ファイル | 内容 |
|---|---|
| `出力.wav` | 処理した音 |
| `出力.params.csv` | 出力パラメータの変化(time_s, source, param_id, title, normalized, display)。source は out = プロセッサが出したもの、edit = コントローラが performEdit したもの |
| `出力.info.txt` | プラグイン・バス・遅延と、処理の前後の全パラメータの値 |

## 例

```
set PLUGIN=C:\Program Files\Common Files\VST3\Example.vst3
MadoiRender classes "%PLUGIN%"
MadoiRender params "%PLUGIN%" --class "Example Mono"
MadoiRender edit "%PLUGIN%" --class "Example Mono" --save example.state
MadoiRender render "%PLUGIN%" --class "Example Mono" --state example.state --set "Attack=Fast" --in a.wav --out b.wav
```
