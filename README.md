# Frontage client

AHO / VSLで描画し、Go製FrontageのC APIを呼び出すWindows・macOS用ゲームクライアントです。タイトルからストーリー、ローカル対戦、AI対戦、サンプルPvE、リプレイ、配置プレビューを開けます。オンライン対戦はWindows版で利用できます。

盤面・手札・資材・合法手はGo側から取得し、ゲームのルールやNPCの判定はバックエンドで行います。本編のカードや駒にも既存の画像素材を使用します。

## 起動・操作

```powershell
.\build\vs2026\Release\frontage_client.exe
# 本編のモードを直接開く
.\build\vs2026\Release\frontage_client.exe --story --seed 42
.\build\vs2026\Release\frontage_client.exe --ctf --seed 42
.\build\vs2026\Release\frontage_client.exe --duel --seed 42
.\build\vs2026\Release\frontage_client.exe --siege --seed 42
# AIとの対戦を直接開く
.\build\vs2026\Release\frontage_client.exe --ai duel --seed 42
# サンプルPvEを直接開く
.\build\vs2026\Release\frontage_client.exe --game --seed 1
```

### 本編

「ストーリー」またはEnterでリーダー選択を開きます。12人の候補から固有スキルを確認して1人を決定し、3×3の殲滅戦、5×5の攻城戦、7×7のボス戦を順に攻略します。勝利後にカード報酬を選び、商人での購入・除外か、祈りによる次戦の資材補給へ進みます。自陣の土地・防壁・資材はGoのルールに従って次戦に持ち越します。

手札を選ぶと種類別のコストと必要な土地を確認できます。使えるカードは合法な対象マスが光り、複数の対象は順に選びます。盤面の駒をクリックすると移動・攻撃先が光ります。建築家の「建設」やリーダーの発動スキルは右側のボタンから使えます。土地には産出する資材の種類・量が、左側には陣営ごとの資材残高が表示されます。右クリックで選択解除、Rで開始し直し、Escでタイトルへ戻ります。

本編の盤面は旧版と同じ45度の見下ろし視点です。光るマスや駒は、画面に見えている位置をクリックして選びます。

ローカル対戦では、1台のPCで両者が順にリーダーを選びます。開戦時と手番交代時は、操作する人が交代してから「手札を表示」を押します。

| モード | 勝利条件 |
| --- | --- |
| CTF | 左右の戦線に分かれた7×7盤面で、敵の城を占有して手番を終了します。ローカルでは敵リーダーの撃破でも勝利できます。 |
| 決闘 | 7×7盤面で相手のリーダーを撃破します。 |
| 攻城戦 | 先攻は5×5盤面の中央の城を占有して手番を終了します。後攻は40手番守り切ると勝利します。 |

### AIと対戦

タイトルの「AIと対戦」から、CTFと決闘を1人で遊べます。あなたが先攻で、後攻はバックエンドの学習済みモデル（`rl/models/<mode>.safetensors`）が操作します。自分のリーダーを決めた後に、AIのリーダーも選びます。デッキはリーダーごとの初期デッキです。「おまかせ」を押すとシードから選ばれます。AIの手は間隔を空けて1手ずつ盤面に反映されます。AIの手札は表示されず、直前の操作だけを手札の上に表示します。

推論はゲームDLLの`FrontageLoadPolicy`・`FrontageSuggestCommand`で行い、`FrontageSetGameViewer`で状態をあなたの手札に限定します。これらを公開していない古いDLLや、モデルがない場合はボタンが無効になります。モデルはビルド時に`FRONTAGE_MODEL_DIR`（既定は`<バックエンド>/rl/models`）からEXEの横の`models/`へコピーし、試遊版にも同梱します。

### オンライン対戦

両者がタイトルの「オンライン対戦」で同じサーバーとモードを選び、「対戦相手を探す」を押します。デッキには、既定の光の初期デッキ、カードキーを8～40枚並べたJSON、ストーリーのリプレイJSONLを指定できます。TLSを設定したサーバーでは「TLSを使用」を選びます。

```powershell
# バックエンドのビルド済みサーバーを起動
& 'C:/Users/user/GolandProjects/frontage/build/frontage-server.exe' -addr 127.0.0.1:8275
# クライアントから接続する例
.\build\vs2026\Release\frontage_client.exe --online 127.0.0.1:8275 duel --deck deck.json
```

オンライン対戦では、バックエンドの `frontage.exe` がマッチング、TLS、対戦コマンドを処理します。オンライン対応のCLIを本編DLLと同じ場所に用意すると、ビルド時にCLIと既定のデッキを同梱します。`FRONTAGE_ONLINE_CLI` でCLIの場所を指定できます。

### リプレイ

ストーリーとローカル対戦は開始時からバックエンドで記録します。対局中や結果画面の「リプレイを保存」で、その時点までの記録を `.jsonl` ファイルに保存できます。ローカル対戦のファイルでは両者の記録済みの手札を確認できます。

タイトルの「リプレイを開く」でファイルを選びます。「前へ」「次へ」で一手ずつ確認し、「再生」で自動送りできます。「最初」「最後」で記録の両端へ移動します。Go版の `frontage.exe -record` が出力したファイルも開けます。

```powershell
.\build\vs2026\Release\frontage_client.exe --replay match.jsonl
```

保存ボタンの表示には `FrontageStartGameReplay` と `FrontageGetGameReplay` を公開する本編DLLが必要です。

### サンプルゲーム

| 操作 | 動作 |
| --- | --- |
| タイトルの「サンプルゲーム」 | サンプルPvEを開始 |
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

### macOS

CMake、Ninja、C++26対応のClang、Go/cgo、Vulkan SDK（`glslc`とMoltenVK）、macOS用にビルド・インストールしたAHO/VSLを使用します。AHOは `e7da943f`、Goバックエンドは `main` の `a5d9491` で動作確認しています。AHOの依存パッケージを別のプレフィックスに入れた場合は、そこも `CMAKE_PREFIX_PATH` に追加してください。

決闘、攻城戦、リーダー選択には本編C API v2が必要です。リプレイを記録するには `FrontageStartGameReplay` と `FrontageGetGameReplay` も必要です。

バックエンドの既定の場所は `~/GolandProjects/frontage` で、`-DFRONTAGE_ENGINE_ROOT` で変更できます。ライブラリ名は `frontage-game.dylib` と `libfrontage-game.dylib` のどちらでも構いません（両方ある場合は `lib` 付きを使います。ヘッダーも同じ名前にします）。ビルド済みのdylibがある場合、最初の手順は不要です。`AHO_PREFIX` はAHOのインストール先、`TINYGLTF_DIR` は単一ヘッダー版 `json.hpp` を含むディレクトリです。

```sh
(
    cd ~/GolandProjects/frontage
    mkdir -p build samplegame/build
    CGO_ENABLED=1 go build -mod=readonly -buildmode=c-shared -o build/frontage-game.dylib ./lib/game
    cd samplegame
    CGO_ENABLED=1 go build -mod=readonly -buildmode=c-shared -o build/frontage-client.dylib ./lib/client/io
)
install_name_tool -id @rpath/frontage-game.dylib ~/GolandProjects/frontage/build/frontage-game.dylib
install_name_tool -id @rpath/frontage-client.dylib ~/GolandProjects/frontage/samplegame/build/frontage-client.dylib
codesign --force --sign - ~/GolandProjects/frontage/build/frontage-game.dylib
codesign --force --sign - ~/GolandProjects/frontage/samplegame/build/frontage-client.dylib

cmake -S . -B build/macos -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_COMPILER="$(brew --prefix llvm)/bin/clang++" \
    -DCMAKE_OBJCXX_COMPILER="$(brew --prefix llvm)/bin/clang++" \
    -DCMAKE_PREFIX_PATH="$AHO_PREFIX;$VULKAN_SDK" \
    -DFRONTAGE_JSON_INCLUDE_DIR="$TINYGLTF_DIR"
cmake --build build/macos
ctest --test-dir build/macos --output-on-failure
./build/macos/frontage_client --game --seed 1
```

MoltenVKは1.4.2で動作確認しています。Vulkan SDK 1.4.309付属のMoltenVKではフレームを取得できず、画面を描画できません。起動時に `VK_DRIVER_FILES` で1.4.2の `MoltenVK_icd.json` を指定してください。実ウィンドウでの検証は `./build/macos/frontage_client --verify-engine build/macos/verify-engine` で実行できます。

### Windows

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
- 本編C APIはバックエンドの`build/frontage-game.h`・`.lib`・`.dll`です。
- サンプルC APIはバックエンドの`samplegame/build/frontage-client.h`・`.lib`・`.dll`です。既定のバックエンドは`C:/Users/user/GolandProjects/frontage`です。
- GLFWとsaitekikuukan: 指定AHOビルドの`_deps`。古い`AHO_HOME`・`VSL_HOME`環境変数は使用しません。

```powershell
cmake --preset windows-vs2026 -DAHO_ROOT=C:/path/to/AHO -DAHO_BUILD_DIR=C:/path/to/AHO/build/vs2026 -DFRONTAGE_ENGINE_ROOT=C:/path/to/frontage -DFRONTAGE_CAPI_DIR=C:/path/to/frontage/samplegame/build -DFRONTAGE_GAME_API_DIR=C:/path/to/frontage/build
```

Visual Studioのラッパーでは`FrontageAhoRoot`・`FrontageBackendBuild`・`FrontageGameRoot`・`FrontageCApiDir`・`FrontageGameApiDir`の各MSBuildプロパティで指定できます。

`frontage-game.dll`・`frontage-client.dll`・`glfw3.dll`はビルド時にEXEの横へコピーします。DLLだけを更新した場合も、再ビルドでコピーされます。AHOとゲームDLLはx64版を使ってください。

`thirdparty`には既存の`stb_image.h`・`stb_image_write.h`・`stb_truetype.h`を用意します。JSONはAHOのtinygltf依存にあるamalgamated `json.hpp`をビルド先へコピーします。`FRONTAGE_STB_INCLUDE_DIR`・`FRONTAGE_JSON_INCLUDE_DIR`で変更できます。

シェーダーは`shaders/client`からビルド時にコンパイルします。開発用ビルドはソースツリー内の素材を参照し、起動ディレクトリには依存しません。

## Windows x64の試遊版ZIP

生成済みの本編・サンプルDLLと、AHOのReleaseライブラリを用意します。ビルドPCではVisual Studioのx64再頒布用ランタイム、Goのライセンスファイル、Goのモジュールキャッシュにある`github.com/google/uuid@v1.6.0`のライセンスも使用します。

```powershell
cmake --preset windows-portable
cmake --build --preset windows-portable
cpack --config build/portable/CPackConfig.cmake -C Release
```

`build/dist/Frontage-0.2-Windows-x64-preview.zip`を展開し、フォルダー内の`frontage_client.exe`を起動します。シェーダーと画像はEXEの場所を基準に読み込みます。生成素材は採用一覧のPNGを同梱します。対象PCにはVulkan 1.3対応GPUドライバーが必要です。

外部配布に向けて、静的リンクするAHO / VSLのGPLv3と、クライアントおよびバックエンドのライセンスの組み合わせを確認してください。ZIPには現行のライセンス表記を収録しています。

## バックエンドのC API

本編は`lib/game`のAPI v2に対応し、従来のv1も読み込めます。現在のDLLでは`FrontageCreateGame`に`story`、`duel`、`siege`、`ctf`のいずれかとシードを渡します。`state.phase`と`state.battle`に応じて描画し、`state.legal`の操作文字列をそのままDLLへ送ります。リーダー候補、固有スキル、資材、支払額、必要土地、複合カードの効果順をJSONから取得します。操作は別スレッドで処理し、終了時は呼び出しの完了を待ってセッションを閉じます。

サンプルは`samplegame/lib/client/io`の専用APIを使用します。どちらのゲームもDLLから受け取ったUTF-8文字列は、同じDLLの解放関数で解放します。

ゲーム生成・状態取得・操作・キャンセル・破棄・文字列解放を公開しています。`SampleGameAPIVersion()`は1です。25種への拡張も同じABIで、JSONの`catalogue`、`shield`、`poison_turns`、`move_range`、`on_summon`、`summon_value`、`skills`、`structures`、`structure_catalogue`を取得します。追加フィールドのない旧版の状態も読み込めますが、建設と建物を使うには更新済みDLLが必要です。

スキルは`state.legal`の`kind="skill"`・`source`・`skill`・`targets`で選び、対応する`command`をそのままDLLへ渡します。`targets`には発動元を含めません。スキル名・費用・説明・使用可否と、建物の情報はDLLの返すデータを表示します。

ハンドルはGoポインターではなく数値IDで、対戦ごとに独立しています。取得したUTF-8 JSONはコピー後に同じDLLの`FreeSampleGameString`で解放します。

サンプルの終了・再挑戦時は、キャンセルを要求し、完了を待ってハンドルを破棄します。

バックエンドを変更した場合は、そのリポジトリで再生成します。

```powershell
cd C:\Users\user\GolandProjects\frontage
.\tools\build-windows-game.ps1
.\samplegame\tools\build-windows-client.ps1
```

各スクリプトはGo/ZigでDLLとヘッダーを作り、Visual Studioの`lib.exe`でMSVC用LIBを生成します。本編CLIは`build/frontage.exe`、サンプルCLIは`samplegame/build/sample-game.exe`に出力します。サンプルAPIの契約はバックエンドの`samplegame/lib/client/io/SAMPLE_GAME_C_API.md`を参照してください。

## 検証

```powershell
ctest --preset windows-debug
ctest --preset windows-release
# 本編のバックエンド用リプレイを、画面のクリックで再生
.\build\vs2026\Debug\frontage_client.exe --verify-main-game C:/Users/user/GolandProjects/frontage/cmd/frontage/testdata build/vs2026/verification/main-game
# サンプルDLLの実ゲームをGPU上のクリックで操作
.\build\vs2026\Debug\frontage_client.exe --verify-engine build/vs2026/verification/dll-debug
# タイトル・配置プレビューの描画と操作
.\build\vs2026\Debug\frontage_client.exe --verify build/vs2026/verification/graphics-debug
```

CTestでは配置状態、ヘルプ、状態スキーマ、追加メタデータ、指定DLLのロード・メモリ所有権・不正操作の原状維持・独立した2対戦の同時戦闘・中断・破棄を確認します。建設では召喚直後の拒否、疾風後の使用可否、駒の消滅と防壁への置換、費用、占有マスへの召喚拒否を確認します。さらにシード1・2・3・7・42・99の対戦をGoのAIで進め、全25種の使用、毒・シールド状態、斥候の距離2の合法手、建設と建物破壊を確認します。

`--verify-main-game`は実際のGPUピッキングでリーダー選択、固有スキル、土地の資材産出、建設、ストーリー全3戦、商人での購入・除外、CTFの手札の引き渡しと決着、AIとの決闘（AIの手札が見えないこと、AIの手番に操作できないこと、AIの勝利まで）を確認し、各画面のPNGを保存します。

`--verify-engine`は全25種の一覧とページ送り、スキルボタンの使用可否、建設、建物の選択、召喚、召喚酔いの拒否、疾風、移動、火球、マナと手札の消費、NPC応答、自動戦闘、勝敗、リサイズ、初期状態への再開を確認します。再開後はGoの推奨手をカード・スキル・対象マスのGPUクリックで対戦終了まで実行し、実際に現れた建物・シールド・毒・斥候の詳細画面も保存します。PNG、建設直後と最終状態のJSON、`verification.txt`を保存します。

## AHOの利用と実装の入口

- `src/backend`: 指定のC APIを直接呼ぶ対戦セッションと、取得した状態。
- `src/scene/main_game`: 本編のストーリーとCTFの画面、戦闘間の選択、CTFの手番交代。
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

`tools/art/pack.json`はサンプル用、`tools/art/main-game-pack.json`は本編用です。`--pack main-game`を付けて本編のカード、リーダー、敵将の絵を生成・検証できます。`resource/image/generated/<revision>/`にPNG、正確なプロンプト・APIワークフロー・seed・生成時間を記録したJSON、ComfyUIの画面で読み込める`.workflow.json`を保存します。PNGにも画面用ワークフローを埋め込みます。同じプロンプトとseedの生成済みファイルは検証して再利用し、別案はrevisionを変えて保存します。

採用素材はサンプルのカード25枚とコア・防壁・地面2点・タイトル背景、本編のカード67枚・リーダー12人・敵将1人です。各パックのrevisionで素材ごとの採用案を管理し、コマンドで`--revision`を指定すると新しい保存先へまとめて生成します。生成したPNGまたは`.workflow.json`をComfyUIへ読み込むと、その画像のプロンプト・seed・モデル・処理を画面から再利用できます。

`resource/image/generated/catalogue.json`でゲームに使う画像を選択します。ゲームは起動時にこの対応表を読み、保存済みPNGをAHOのTextureで表示します。生成後はゲームを再起動してください。タイトル、地面、コア、建物、カードの画像をこの対応表から取得し、未登録の素材には既存表示を使います。

カード一覧には絵柄と効果を表示し、対戦中は左側のプレビューで選択・ホバー中のカードや駒を確認できます。ゲームの能力値やルールは引き続きGoの状態を使います。

参照: [ComfyUI公式導入手順](https://docs.comfy.org/installation/comfyui_portable_windows)、[FLUX.2 klein 4B公式モデル](https://huggingface.co/black-forest-labs/FLUX.2-klein-4B)、[公式ワークフロー](https://docs.comfy.org/tutorials/flux/flux-2-klein)。
