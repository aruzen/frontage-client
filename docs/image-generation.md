# ローカル画像生成ガイド

このプロジェクトのカード・駒・建物・地面・タイトル背景を、このPCのComfyUIとFLUX.2 klein 4B FP8で生成する手順です。生成したPNGをゲームがAHO経由で読み込みます。ゲームの起動や対戦にはComfyUIを起動しておく必要はありません。

以下のPowerShellコマンドは、特記がなければリポジトリ直下で実行します。

```powershell
Set-Location 'C:\Users\user\source\repos\aruzen\frontage-client'
$artPython = Join-Path $env:USERPROFILE 'AI/ComfyUI_windows_portable/python_embeded/python.exe'
```

## 普段の操作

このPCには生成環境を導入済みです。通常はセットアップをやり直す必要はありません。

```powershell
# 生成サーバーを起動。準備完了まで待ち、起動済みならそのまま使う
.\tools\art\Start-LocalArt.ps1

# 登録済み素材を確認。画像生成は行わない
& $artPython -s .\tools\art\generate_pack.py --list

# 建築家の画像だけ作成・登録する。既存画像が一致していれば再利用する
& $artPython -s .\tools\art\generate_pack.py --only architect

# 採用画像を検証し、一覧画像を作る
& $artPython -s .\tools\art\review_pack.py

# 本編の素材を生成・再開し、一覧画像を作る
& $artPython -s .\tools\art\generate_pack.py --pack main-game
& $artPython -s .\tools\art\review_pack.py --pack main-game

# 開いているゲームを終了してから起動する
.\build\vs2026\Release\frontage_client.exe --game --seed 1

# 制作が終わったら生成サーバーを停止する
.\tools\art\Stop-LocalArt.ps1
```

ブラウザーで操作する場合は、起動後に `http://127.0.0.1:8188` を開きます。ログは `C:/Users/user/AI/logs/comfy.stdout.log` と `comfy.stderr.log` に保存されます。

`generate_pack.py`は画像を生成・再利用するたびに、その画像をゲームの採用一覧へ登録します。試作画像だけを作りたい場合は、後述の「採用を変えずに試作する」を使ってください。

## 構成と保存先

| 項目 | 設定・保存先 |
| --- | --- |
| 生成環境 | `C:/Users/user/AI/ComfyUI_windows_portable` |
| ComfyUI | Portable NVIDIA v0.43.0。導入時に固定したバージョン |
| 画像モデル | `flux-2-klein-4b-fp8.safetensors` |
| テキストエンコーダー | `qwen_3_4b.safetensors` |
| VAE | `flux2-vae.safetensors` |
| 接続先 | `http://127.0.0.1:8188` |
| 基本生成設定 | Euler、4ステップ、CFG 1.0、1枚ずつ生成 |
| 基本サイズ | 本編のカード・リーダーは768×768。サンプルのカード・駒・建物・地面は1024×1024、タイトルは1280×800 |
| 素材の定義 | [サンプルの素材](../tools/art/pack.json)、[本編の素材](../tools/art/main-game-pack.json) |
| 個別プロンプト | [`tools/art/prompts/`](../tools/art/prompts/) |
| 生成物 | `resource/image/generated/<revision>/` |
| ゲームの採用一覧 | [`resource/image/generated/catalogue.json`](../resource/image/generated/catalogue.json) |
| 試作の保存先 | `output/local-art/`。Gitの対象外 |
| 確認用一覧 | サンプルは `build/art/contact-sheet.png`、本編は `build/art/main-game-contact-sheet.png`。どちらも隣に検証結果のJSONを保存。Gitの対象外 |

導入・生成時に動作確認したGPUはRTX 4070、VRAM 12GBです。ComfyUI同梱のPythonを使うため、システムのPythonへ機械学習用パッケージを追加する必要はありません。上のコマンドで使う`$artPython`には、その同梱Pythonのパスを設定しています。

起動スクリプトはローカル接続に限定し、`--offline`・`--disable-all-custom-nodes`を指定します。初回のモデル取得にはインターネット接続が必要ですが、導入済みモデルでの生成はこのPC内で行います。

サンプルはカード25枚とコア・防壁・地面2点・タイトル背景の計30点です。本編はカード67枚、選択リーダー12人、敵将1人の計80点です。パックの定義で生成する素材を管理し、共通の`catalogue.json`でゲームに採用する版を指定します。

## 新しいカードの画像を追加する

1. バックエンドが返すカードの`key`を確認します。カード名ではなく、`soldier`のような識別子を使います。
2. 本編は`main-game-pack.json`、サンプルは`pack.json`へ1件追加します。人物・ユニットは`portraits`、呪文は`icons`、本編の土地は`lands`です。
3. そのキーだけ生成し、一覧とゲーム画面で確認します。

例えばバックエンドに`knight`というカードを追加した場合、`portraits`配列へ次の要素を追加します。既存要素との間にカンマを入れてください。

```json
{
  "key": "knight",
  "seed": 110450,
  "revision": "v1",
  "subject": "One adult knight with worn bronze armor, a teal cloak and a calm determined face."
}
```

```powershell
& $artPython -s .\tools\art\generate_pack.py --only knight
& $artPython -s .\tools\art\review_pack.py
```

本編のカードなら生成・確認コマンドの両方に`--pack main-game`を付けます。本編のカードとリーダーは、盤上で顔や効果を見分けやすい大きさと配色を共通の指示にしています。土地は斜め上から見た小さな風景として描きます。

この例では`resource/image/generated/v1/knight.png`などが作られ、採用一覧に`card.knight`が自動登録されます。`portraits`・`icons`・`lands`の`key`にはバックエンドの識別子をそのまま記入します。ゲームを再起動すると、対応するカード・駒に画像が表示されます。

既存のカード表示に画像を追加するだけなら、C++の編集や再ビルドは不要です。カード自体の追加・能力・合法手はバックエンド側の仕事です。バックエンドを更新した場合のDLL生成・取り込みは[README](../README.md#バックエンドのc-api)を参照してください。

## 別案を作り、採用版を管理する

別案は既存ファイルを上書きせず、`revision`を変えて保存します。名前には英数字・`_`・`-`が使えます。

普段は`pack.json`の対象素材の`subject`や`seed`を調整し、その素材の`revision`を未使用の値へ変更してから生成します。例えば建築家なら、既存要素に`"revision": "architect-v5"`を追加します。

```powershell
& $artPython -s .\tools\art\generate_pack.py --only architect
```

建築家は`prompt_file`を使用しているため、絵の指示を変える場合はプロンプトファイルを編集・追加して参照先を変更します。`subject`を変えても、この素材のプロンプトには反映されません。

コマンドで保存先を一時指定することもできます。

```powershell
& $artPython -s .\tools\art\generate_pack.py --only architect --revision architect-v5
```

`--revision`は選択した全素材の保存先を上書き指定し、採用一覧も更新します。`pack.json`自体は変更しないため、その版を継続採用するなら素材側の`revision`にも同じ値を記録してください。記録しないまま通常の全件生成を実行すると、定義にある以前の版へ採用が戻ります。

保存先の優先順位は、コマンドの`--revision` → 素材ごとの`revision` → `pack.json`全体の`revision`です。

同じ保存先にプロンプト・seedの一致する画像とメタデータがあれば、ハッシュを確認して再利用します。プロンプトやseedが違う場合、または画像が生成後に変更されている場合は停止します。サイズやワークフローを変える場合も新しいrevisionを使ってください。

全件を作成・再開するコマンドは次のとおりです。通常の追加・修正には`--only`を付けると対象を絞れます。

```powershell
& $artPython -s .\tools\art\generate_pack.py
& $artPython -s .\tools\art\generate_pack.py --only architect soldier
```

## 採用を変えずに試作する

[`comfy_client.py`](../tools/art/comfy_client.py)は、指定先へ画像を生成するだけで採用一覧を変更しません。まず既存の建築家プロンプトで試す例です。

```powershell
& $artPython -s .\tools\art\comfy_client.py `
  --prompt-file .\tools\art\prompts\architect-v2.txt `
  --seed 110451 --width 1024 --height 1024 `
  --name architect-preview `
  --out .\output\local-art\architect-preview-01.png
```

同名PNGがある場合は上書きせずに停止します。次の試作には`architect-preview-02.png`など、新しい出力名を指定してください。サイズは各辺256以上、16の倍数を指定します。

気に入った案は、使ったプロンプト・seed・サイズを`pack.json`へ登録して`generate_pack.py`で生成すると、採用一覧とハッシュ付きメタデータまで揃います。

生成済みの試作PNGをそのまま採用したい場合は、PNG・同名の`.json`・`.workflow.json`を新しいrevisionフォルダーへコピーし、試作の`.json`にPNGのSHA256を`sha256`として追加します。そのうえで採用一覧の対応パスを変更してください。`comfy_client.py`単体のメタデータには`sha256`がないため、コピーだけでは`review_pack.py`の検証を通りません。継続管理するプロンプト・seed・revisionも`pack.json`へ記録します。

## プロンプトと絵柄の調整

`pack.json`の`style`が共通の絵柄、`subject`が各素材の題材です。現在は深い青緑の影、琥珀色の光、輪郭を読み取りやすくしたピクセルアートで統一しています。

| 項目 | 効果 |
| --- | --- |
| `subject` | 描く人物・物体・色・装備などを指定 |
| `seed` | 乱数を固定。題材を保った別案はseedを変えて比較 |
| `revision` | その素材の保存先と採用版を指定 |
| `width` / `height` | 出力サイズ。省略時は1024×1024 |
| `style` | 素材ごとの絵柄。全体の`style`を置き換える |
| `plain_canvas` | アイコン・地面・背景に、枠やUIを含めにくい構図の指示を使う |
| `prompt_file` | `tools/art/`からの相対パス。ファイル全文をプロンプトとして使用 |

通常は共通の絵柄・種類ごとの構図・`subject`を組み合わせます。`prompt_file`がある素材は、この組み立てを行わずファイル全文を使います。共通の`style`や素材の`subject`も自動では追加されません。

カード名・数値・枠はゲーム側で描画するため、生成画像には文字・数値・枠・ロゴを入れない指示を使っています。人物は顔を大きく、魔法は主なモチーフを1つに絞ると、盤面の小さな表示でも識別しやすくなります。タイトルは左側にメニューを重ねるため、左半分を静かな構図にします。

建物や地面など、カード以外の素材は`other`へ追加します。こちらは`key`に`structure.barricade`・`tile.grass`などの完全なキー、`file`に保存ファイル名、`kind`に`portrait`・`icon`・`tile`・`scene`のいずれかを指定します。画面で使う新しい種類のキーを追加する場合は、対応する表示側もそのキーを参照する必要があります。

## ゲームへの反映と元の画像への戻し方

ゲームは[`src/resource/artwork.cpp`](../src/resource/artwork.cpp)で採用一覧を最初の参照時に1回読み込み、保存済みPNGを表示します。画像・採用一覧だけの変更ならビルドは不要ですが、開いているゲームの再起動が必要です。

採用一覧は次の形式です。パスは`resource/`を基準にします。

```json
{
  "version": 1,
  "assets": {
    "card.architect": "image/generated/v2/architect.png",
    "structure.barricade": "image/generated/v2/barricade.png",
    "tile.grass": "image/generated/v4/grass.png",
    "title": "image/generated/v3/title.png"
  }
}
```

これは形式の抜粋です。実際の一覧を編集する場合は、他の素材の登録を残したまま対象の行だけ変更してください。

元の画像へ戻すには、対象キーのパスを保存済みの旧PNGへ戻し、`pack.json`のプロンプト・seed・revisionも旧版に合わせます。その後、検証してゲームを再起動します。

未登録のキーは既存画像やバックエンドの識別アイコンへ切り替わります。一方、登録したパスにファイルがない場合やJSONが壊れている場合は読み込みエラーになります。絶対パスと`..`を含むパスは使えません。

## 検証と生成履歴

```powershell
& $artPython -s .\tools\art\review_pack.py
```

この確認では、定義した全素材が採用一覧にあること、PNGのSHA256がメタデータと一致すること、同一画像の重複がないこと、PNGに生成ワークフローが埋め込まれていること、極端に単色の画像でないことを検証します。

`build/art/contact-sheet.png`で全素材を見比べ、最後にゲームの手札・盤面・カード一覧・選択プレビューで小さく表示したときの見え方を確認してください。機械的な検証だけでは絵の内容や読みやすさまでは判定できません。

各生成物は次の3ファイルをまとめて保管します。

| ファイル | 内容 |
| --- | --- |
| `<name>.png` | ゲームで表示する画像。API用と画面用の生成ワークフローも埋め込み |
| `<name>.json` | 正確なプロンプト、seed、サイズ、APIワークフロー、生成時間。pack生成ではSHA256も追加 |
| `<name>.workflow.json` | ComfyUIの画面で読み込めるノード構成 |

PNGまたは`.workflow.json`をComfyUIの画面へ読み込むと、生成時の設定を画面で確認・再利用できます。ブラウザー上で生成しただけでは、ゲームの採用一覧は更新されません。

同じモデル・プロンプト・seedを使って再生成できますが、ComfyUI・モデル・実行環境を変更した場合まで完全な画素一致を保証するものではありません。採用したPNG自体と生成履歴を保管してください。

## 環境の再導入・別のPCへの導入

導入内容は[`tools/art/local-models.json`](../tools/art/local-models.json)に固定してあり、公式配布URL・容量・SHA256で検証します。Python 3.11以降、7-Zip、対応するNVIDIA環境を用意して実行します。このPCではPython 3.14の実行ファイルを直接指定します。`py`ランチャーにはPython 3.9だけが登録されているため、`py -3.14`は使いません。別のPCでは`$setupPython`を用意したPythonの実行ファイルへ変更してください。

```powershell
$setupPython = Join-Path $env:LOCALAPPDATA 'Programs/Python/Python314/python.exe'
& $setupPython .\tools\art\setup_local_art.py
.\tools\art\Start-LocalArt.ps1
```

既存ファイルを検証し、不足分を取得します。中断したダウンロードは再開でき、導入記録は`C:/Users/user/AI/frontage-local-art-install.json`へ保存します。取得ファイルは合計約14.5GBで、さらにComfyUIの展開先と生成物の空き容量が必要です。モデルや生成環境本体をリポジトリへ入れる必要はありません。

別の場所へ導入する場合は、セットアップ・起動・停止に同じ場所を渡し、`$artPython`も変更します。

```powershell
& $setupPython .\tools\art\setup_local_art.py --root 'D:\FrontageAI'
.\tools\art\Start-LocalArt.ps1 -InstallRoot 'D:\FrontageAI'
$artPython = 'D:\FrontageAI\ComfyUI_windows_portable\python_embeded\python.exe'
# 生成・検証を行った後
.\tools\art\Stop-LocalArt.ps1 -InstallRoot 'D:\FrontageAI'
```

ポートを変える場合は`Start-LocalArt.ps1 -Port 8189`で起動し、生成コマンドにも`--server http://127.0.0.1:8189`を付けます。

## 困ったとき

| 症状 | 確認・対応 |
| --- | --- |
| 接続できない | `Start-LocalArt.ps1`を実行し、準備完了を確認。接続先と起動ポートを揃える |
| 起動中に終了する・モデルが見つからない | `comfy.stderr.log`を確認。`local-models.json`にあるファイル名・配置と照合する |
| VRAM不足 | 他のGPU利用アプリを終了し、まず1枚・通常サイズで生成する。初回はモデル読み込みに時間がかかる |
| `Existing artwork has a different prompt/seed` | 同じ保存先に別の指示の画像がある。新しいrevisionを指定する |
| `Artwork has changed since generation` | PNGと記録のハッシュが不一致。元のファイルを復元するか、新しいrevisionで作り直す |
| `FileExistsError` | 単体生成の出力PNGが既にある。新しい出力名を指定する |
| 生成したのにゲームの絵が変わらない | 単体の試作なら採用登録が必要。`catalogue.json`のキーとパスを確認し、ゲームを再起動する |
| 全件生成したら前の絵へ戻った | 一時指定したrevisionを`pack.json`にも記録する |
| 検証で`sha256`がないと言われる | 単体生成の試作を直接採用していないか確認。pack生成で履歴を揃えるか、採用PNGのハッシュを記録する |
| 生成がタイムアウトする | ComfyUIの履歴とログを確認。サーバー側では生成が継続している場合がある |

実装の入口は[`generate_pack.py`](../tools/art/generate_pack.py)、[`comfy_client.py`](../tools/art/comfy_client.py)、[`review_pack.py`](../tools/art/review_pack.py)です。モデルの配布元と公式手順へのリンクは[`local-models.json`](../tools/art/local-models.json)にまとめています。
