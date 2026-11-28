# Frontage client

AHO / VSLで描画し、Go製FrontageのC APIを直接呼び出すWindows用ゲームクライアントです。5×5のローカルPvEで、25種類のカード、召喚、魔法、移動、攻撃、スキル、建設、NPC、勝敗、再挑戦まで操作できます。

盤面・手札・HP・マナ・合法手はGo側から取得します。ゲームのルールやNPCの判定をC++へ複製しません。

## 起動・操作

```powershell
.\build\vs2026\Release\frontage_client.exe
# 直接PvEを開く場合
.\build\vs2026\Release\frontage_client.exe --game --seed 1
```

| 操作 | 動作 |
| --- | --- |
| タイトルの「ローカルPvEを始める」 / Enter | 対戦を開始 |
| 手札 → 光るマスをクリック | 召喚・対象指定の魔法。転移は移動元と移動先を選択 |
| 対象のないカード → 「このカードを使用」 | 叡智・火炎嵐などを使用 |
| 味方ユニット → 光る移動先・敵をクリック | 移動または攻撃 |
| スキルを持つユニット → 盤面右のスキルボタン | スキルを発動。追加対象がある場合は光るマスを選択 |
| 敵味方の駒をクリック | HP・攻撃・射程・移動距離・毒の残り手番・シールド・凍結を確認 |
| 建物をクリック | 所有者・HP・シールド・説明を確認。カードや攻撃の対象はGoの合法手に従う |
| 画面上の「カード一覧」 | 全カードの定義と説明を表示。ページ送りで切り替え、戻る / Esc / 右クリックで閉じる |
| 「手番を終了 / NPCへ」 | NPCが応答し、次の手番へ進む |
| 「おすすめの1手」 | Go側のAIが選んだ1手を実行 |
| 「残りを自動対戦」 | 双方を自動操作して勝敗まで進行 |
| 右クリック / 選択を解除 | 選択を解除 |
| R / 最初からやり直す | 新しい対戦を開始 |
| Esc / タイトルへ | 対戦を閉じてタイトルへ戻る |
| F12 | `build/vs2026/screenshots/frontage.png`に保存 |

コアHP20、初回マナ4、各側50枚デッキ（25種類×2枚）、初期手札6枚です。召喚直後の行動制限・凍結・毒・シールド・移動範囲・召喚時効果・スキル・建物の占有・コストはGo側で判定します。斥候の距離2移動や、魔法の単体・全体・対象なしの操作も、Goの合法手をそのまま使用します。

バトルログとカード一覧もGo側から取得します。盤上の「盾」は残り軽減量、「毒」は残り発動手番数です。カードと駒にはローカル生成した画像を使い、未登録の対象には既存素材やバックエンドの識別アイコンを使います。カード名・能力値・説明をクライアントへ複製しません。

初期手札の建築家で建設を試すには、6枚目の建築家をB4へ召喚し、残った手札の4枚目の疾風をB4へ使用します。B4の建築家を選び、盤面右の「建設 / 1」を押すと、建築家が消えて同じマスにHP6の防壁が建ちます。召喚直後・行動済み・凍結・マナ不足などで使えない場合はボタンが無効になります。

防壁は駒とは別の層に表示し、所有者の色とHP、シールドを示します。移動・召喚・転移を妨げ、敵の攻撃や対応する魔法で破壊され、回復魔法で修理できます。建設数と建物破壊数は撃破数と分けて表示します。これらの処理もGo側の既存実装を使用します。

タイトルの「配置プレビュー」または`--sandbox`には、独立した7×7・8体の自由配置も残しています。こちらは対戦状態ではありません。WASD／中央ドラッグで視点移動、ホイールで拡大縮小、Homeで視点を戻せます。

## クライアントのビルド

Visual Studio 2026のC++環境（v145 / x64）、対応するCMake、Vulkan SDK（`glslc`を含む）を使用します。Go DLLが生成済みなら、クライアントのビルドにGo/Zigは不要です。

```powershell
cmake --preset windows-vs2026
cmake --build --preset windows-debug
ctest --preset windows-debug
cmake --build --preset windows-release
```

`frontage-client.sln`からも、x64のDebugまたはReleaseで同じCMake構成をビルド・実行できます。

既定の参照先:

- AHO: `../AHO/build/windows-master-sync` のヘッダー・`build/vs2026/lib/{Debug,Release}/AHOLi.lib`・`VSL.lib`。
- ゲームC API: `C:/Users/user/GolandProjects/frontage/build/frontage-client.h`・`.lib`・`.dll`。
- GLFWとsaitekikuukan: 指定AHOビルドの`_deps`。古い`AHO_HOME`・`VSL_HOME`環境変数は使用しません。

```powershell
cmake --preset windows-vs2026 -DAHO_ROOT=C:/path/to/AHO -DAHO_BUILD_DIR=C:/path/to/AHO/build/vs2026 -DFRONTAGE_ENGINE_ROOT=C:/path/to/frontage -DFRONTAGE_CAPI_DIR=C:/path/to/frontage/build
```

Visual Studioのラッパーでは`FrontageAhoRoot`・`FrontageBackendBuild`・`FrontageGameRoot`・`FrontageCApiDir`の各MSBuildプロパティで指定できます。

`frontage-client.dll`はビルド時にEXEの横へコピーします。DLLだけを更新した場合も、再ビルドでコピーされます。`glfw3.dll`も同じ場所へ配置します。AHOとゲームDLLは元のビルドと同じx64版を使ってください。

`thirdparty`には既存の`stb_image.h`・`stb_image_write.h`・`stb_truetype.h`を用意します。JSONはAHOのtinygltf依存にあるamalgamated `json.hpp`をビルド先へコピーします。`FRONTAGE_STB_INCLUDE_DIR`・`FRONTAGE_JSON_INCLUDE_DIR`で変更できます。

シェーダーは`shaders/client`からビルド時にコンパイルします。素材・シェーダーのパスはビルド時に確定するため、起動ディレクトリには依存しません。現状はソースツリー内の素材を参照し、配布用パッケージ化は別途必要です。

## バックエンドのC API

Go側には`internal/samplegame`と、`lib/client/io/sample_game_api.go`・`sample_game_views.go`を追加しました。PR #22のサンプルゲームを既存エンジン上で使用し、通常サーバーのTCP PvEや既存5関数は維持しています。

ゲーム生成・状態取得・操作・キャンセル・破棄・文字列解放を公開しています。`SampleGameAPIVersion()`は1です。25種への拡張も同じABIで、JSONの`catalogue`、`shield`、`poison_turns`、`move_range`、`on_summon`、`summon_value`、`skills`、`structures`、`structure_catalogue`を取得します。追加フィールドのない旧版の状態も読み込めますが、建設と建物を使うには更新済みDLLが必要です。

スキルは`state.legal`の`kind="skill"`・`source`・`skill`・`targets`で選び、対応する`command`をそのままDLLへ渡します。`targets`には発動元を含めません。スキル名・費用・説明・使用可否と、建物の情報はDLLの返すデータを表示します。

ハンドルはGoポインターではなく数値IDで、対戦ごとに独立しています。取得したUTF-8 JSONはコピー後に同じDLLの`FreeSampleGameString`で解放します。

C++側は重い処理を別スレッドで呼び出し、完了した状態だけを描画します。終了・再挑戦では実行中の処理を中断し、完了を待ってハンドルを破棄します。別プロセスや標準入出力への接続は使っていません。

バックエンドを変更した場合は、そのリポジトリで再生成します。

```powershell
cd C:\Users\user\GolandProjects\frontage
.\tools\build-windows-client.ps1
```

このスクリプトはGo/ZigでDLLとヘッダーを作り、Visual Studioの`lib.exe`でMSVC用LIBを生成します。同じソースから`build/sample-game.exe`も作ります。詳細なABI・メモリ所有権の契約はバックエンドの`lib/client/io/SAMPLE_GAME_C_API.md`を参照してください。

## 検証

```powershell
ctest --preset windows-debug
ctest --preset windows-release
# 指定DLLの実ゲームをGPU上のクリックで操作
.\build\vs2026\Debug\frontage_client.exe --verify-engine build/vs2026/verification/dll-debug
# タイトル・配置プレビューの描画と操作
.\build\vs2026\Debug\frontage_client.exe --verify build/vs2026/verification/graphics-debug
```

CTestでは配置状態、ヘルプ、状態スキーマ、追加メタデータ、指定DLLのロード・メモリ所有権・不正操作の原状維持・独立した2対戦の同時戦闘・中断・破棄を確認します。建設では召喚直後の拒否、疾風後の使用可否、駒の消滅と防壁への置換、費用、占有マスへの召喚拒否を確認します。さらにシード1・2・3・7・42・99の対戦をGoのAIで進め、全25種の使用、毒・シールド状態、斥候の距離2の合法手、建設と建物破壊を確認します。

`--verify-engine`は全25種の一覧とページ送り、スキルボタンの使用可否、建設、建物の選択、召喚、召喚酔いの拒否、疾風、移動、火球、マナと手札の消費、NPC応答、自動戦闘、勝敗、リサイズ、初期状態への再開を確認します。再開後はGoの推奨手をカード・スキル・対象マスのGPUクリックで対戦終了まで実行し、実際に現れた建物・シールド・毒・斥候の詳細画面も保存します。PNG、建設直後と最終状態のJSON、`verification.txt`を保存します。

## AHOの利用と実装の入口

- `src/backend`: 指定のC APIを直接呼ぶ対戦セッションと、取得した状態。
- `src/scene/pve`: 対戦画面。Goが返す合法手に従ってクリックをコマンドへ変換。
- `src/drawer`: AHOのRenderContext／DrawPhase、VSLのTyped Pipeline／TypedFrameResources、AHOのImageReadback。
- `src/resource`: AHOのTexture／Bufferを使う転送。画像のデコードと既存の文字ビットマップを画面へ渡す薄いラッパー。
- `cmake/FrontageCApi.cmake`: 指定ヘッダー・MSVC用LIB・DLL配置。
- `src/obj/board.*` / `src/scene/game`: 独立した配置プレビュー。

入力とリサイズ通知もAHOを利用します。クライアントからVulkanのネイティブ関数を呼びません。以前の未使用カード・glTF・行列バッファ等の試作コードは、現在の実行ターゲットには含めません。

## ローカルでの画像生成

日常の生成操作、新カードの画像追加、試作と採用の切り替え、元の画像への戻し方、環境の再導入は[ローカル画像生成ガイド](docs/image-generation.md)を参照してください。

ComfyUI Portable v0.43.0とFLUX.2 klein 4B FP8を`C:/Users/user/AI`に配置します。モデルは`tools/art/local-models.json`の公式配布URL・容量・SHA256で管理し、`setup_local_art.py`で途中からの再開と検証ができます。ComfyUIは同梱のPythonを使い、制作スクリプトはPython 3.11以降を使います。アーカイブの展開には7-Zipを使います。

```powershell
$setupPython = Join-Path $env:LOCALAPPDATA 'Programs/Python/Python314/python.exe'
& $setupPython tools/art/setup_local_art.py
.\tools\art\Start-LocalArt.ps1
# 起動ログは C:/Users/user/AI/logs、画面は http://127.0.0.1:8188
$artPython = Join-Path $env:USERPROFILE 'AI/ComfyUI_windows_portable/python_embeded/python.exe'
& $artPython -s tools/art/generate_pack.py --only architect
# 全素材を作成・再開
& $artPython -s tools/art/generate_pack.py
# 別案を新しいファイルとして生成
& $artPython -s tools/art/generate_pack.py --revision architect-v5 --only architect
# 画像・ハッシュ・埋め込みワークフローの確認と一覧画像の作成
& $artPython -s tools/art/review_pack.py
# 生成環境を終了するとき
.\tools\art\Stop-LocalArt.ps1
```

`tools/art/pack.json`が絵柄・各素材の題材・seedを管理します。`resource/image/generated/<revision>/`にPNG、正確なプロンプト・APIワークフロー・seed・生成時間を記録したJSON、ComfyUIの画面で読み込める`.workflow.json`を保存します。PNGにも画面用ワークフローを埋め込みます。同じプロンプトとseedの生成済みファイルは検証して再利用し、別案はrevisionを変えて保存します。

採用素材はカード25点とコア・防壁・地面2点・タイトル背景の計30点です。`pack.json`内のrevisionで素材ごとの採用案を管理し、コマンドで`--revision`を指定すると新しい保存先へまとめて生成します。生成したPNGまたは`.workflow.json`をComfyUIへ読み込むと、その画像のプロンプト・seed・モデル・処理を画面から再利用できます。

`resource/image/generated/catalogue.json`でゲームに使う画像を選択します。ゲームは起動時にこの対応表を読み、保存済みPNGをAHOのTextureで表示します。生成後はゲームを再起動してください。タイトル、地面、コア、建物、カードの画像をこの対応表から取得し、未登録の素材には既存表示を使います。

カード一覧には絵柄と効果を表示し、対戦中は左側のプレビューで選択・ホバー中のカードや駒を確認できます。ゲームの能力値やルールは引き続きGoの状態を使います。

参照: [ComfyUI公式導入手順](https://docs.comfy.org/installation/comfyui_portable_windows)、[FLUX.2 klein 4B公式モデル](https://huggingface.co/black-forest-labs/FLUX.2-klein-4B)、[公式ワークフロー](https://docs.comfy.org/tutorials/flux/flux-2-klein)。
