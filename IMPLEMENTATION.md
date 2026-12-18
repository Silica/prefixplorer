# 実装

## 技術スタック

- C++ + SDL3
- Windows向けだがSDL3機能とC++標準ライブラリを中心に使う
- 開発はLinux上で行う

## ディレクトリ構成

- `include/`: アプリのヘッダ
- `src/`: アプリの実装
- `external/`: doctest と SDL3 の C++ ラッパー

## ビルド

- SDL3 / SDL3_ttf の開発パッケージが必要
- ビルドディレクトリ名はCMakeの仕様通り任意で以下は開発環境での例
- 既定では初回の CMake configure 時にインターネットからフォントを取得し、ビルドした実行ファイルと同じディレクトリに配置する
- `-DPREFIXPLORER_DOWNLOAD_UDEV_GOTHIC=OFF` を指定するとフォントのダウンロード/同梱を省略する。オフラインの場合や任意のフォントを使う場合。

### Linux

開発パッケージは Ubuntu 26.04 では `sudo apt install libsdl3-dev libsdl3-ttf-dev` で可

```sh
cmake -S . -B build
cmake --build build
```

実行ファイルは `build/prefixplorer`

```sh
./build/prefixplorer settings.txt
```

手動コンパイル:

```sh
g++ -std=c++20 -Wall -Wextra -Wconversion -Wshadow -Iinclude -Iexternal \
    $(find src -name '*.cpp' ! -name 'platform_*.cpp') src/platform_posix.cpp -lSDL3 -lSDL3_ttf
```


### Windows (MSVC x64)

- DLL版のビルドには [SDL3](https://github.com/libsdl-org/SDL/releases) と [SDL3_ttf](https://github.com/libsdl-org/SDL_ttf/releases) の `devel-*-VC.zip` 開発パッケージが必要
- プロジェクトルートの `setup-windows-deps.bat` は、パッケージを `deps\` にダウンロードし、SHA-256を検証して展開する任意の補助スクリプト。プロジェクトルートで実行する (PowerShell では `.\setup-windows-deps.bat`)。Windows 10/11 標準の `curl`、`tar`、`certutil` を使用する
- 手動で用意する場合は、同じ開発パッケージを `deps\` に展開する。以下はスクリプトを使う場合のビルドコマンド例
- Visual Studio 開発者コマンドプロンプトで次を実行する(バージョン番号は取得したパッケージに合わせる)

```powershell
cmake -S . -B build-windows-x64 -A x64 -DSDL3_DIR="deps\SDL3-3.4.22\cmake" -DSDL3_ttf_DIR="deps\SDL3_ttf-3.2.2\cmake"
cmake --build build-windows-x64 --config Debug
cmake --build build-windows-x64 --config Release
```

- Debug はコンソールアプリ、Release は `WinMain` を使う GUI アプリとしてビルドされる
- 実行ファイルはそれぞれ `build-windows-x64\Debug\prefixplorer.exe` と `build-windows-x64\Release\prefixplorer.exe`
- SDL の DLL とフォントは実行ファイルと同じディレクトリにコピーされる

#### SDL3 / SDL3_ttf の静的リンク

- SDL と SDL_ttf のソースを `deps\SDL` と `deps\SDL_ttf` に clone し、SDL_ttf の submodule も取得する
- 次の例は Release 構成のみを生成し、SDL3 / SDL3_ttf と SDL_ttf の vendored 依存ライブラリを静的にビルドする
- DLL不要で単一exeのみで実行可能になる

```powershell
mkdir deps
cd deps
git clone --depth 1 https://github.com/libsdl-org/SDL.git
git clone --depth 1 --recursive https://github.com/libsdl-org/SDL_ttf.git
cd ..

cmake -S . -B build-windows-static -A x64 -DCMAKE_CONFIGURATION_TYPES=Release -DPREFIXPLORER_USE_STATIC_SDL=ON
cmake --build build-windows-static --config Release
```

### emscripten

- おまけのネタ。ちょっとの手間で通るのでやってみた。
- 主目的のランチャーとしては動かないし特に意味はないんだけど仮想ファイルの編集はちゃんと出来ます。
- SDL3すごいねって話。
- 正式なターゲットではなくビルドを管理していないのでタイミングによって通らなくなっているかもしれません。
- ファイル・ディレクトリ指定は各々調整して下さい。

```sh
em++ -std=c++20 -Wall -Wextra -Wconversion -Wshadow -Iinclude -Iexternal $(find src -name '*.cpp' ! -name 'platform_windows.cpp') --use-port=sdl3 --use-port=sdl3_ttf --use-port=freetype --use-port=harfbuzz -sALLOW_MEMORY_GROWTH=1 -sUSE_WEBGL2=1 -sSTACK_SIZE=1MB --preload-file build/UDEVGothicNFLG-Bold.ttf@font.ttf --preload-file public/data -o public/index.html
```

### テスト

- ビルド: `cmake -S . -B build -DBUILD_TESTING=ON` -> `cmake --build build`
- 実行: `ctest --test-dir build --output-on-failure` (Visual Studio などは `-C Release` を付ける)
- SDL の描画はソフトウェアレンダラーで検証するため、ディスプレイは不要
- 特定のテストだけ実行: `./build/tests/prefixplorer_tests --test-case="Renderer::EnterClip*"` (doctest のフィルタ)

## プラットフォーム依存コード

- `include/platform.h`: 共通インターフェースを宣言
- `src/platform_*.cpp`: OS 固有処理の境界、CMake で対象プラットフォームの実装だけをコンパイルする
- `windows.h` などはこのcppの中でのみincludeする
- アプリケーションコードからはOS判定を排除、テストコードは自由

## 入力と操作

- 操作は `action.h` の `Action` として定義する (例: `tab.close` / `filer.activate` / `editor.save`)
- `input_map.h` がキーボード入力を `Action` へ変換する。コマンド系の操作はキーイベントではなく `Action` だけを受け取る
- `App::PerformAction` がアプリ共通の操作と、フォーカス中のタブ固有の操作を振り分ける
- カーソル移動や文字編集は、キーリピート・修飾キー・表示行数に依存するためエディタ／プロンプト側で処理する
- タッチは `TouchInput` が指イベントを疑似マウスイベントへ翻訳する。位置に依存する操作（タップ / 長押し / ドラッグ）は既存のマウス処理を再利用し、Action にはしない。タッチと同じ位置・時間帯に SDL / OS が別途合成したマウスイベントは二重処理を避けるため無視する
- ゲームパッドは `input_map.h` の `ResolveGamepadAction` が同じ `Action` を返す。キー割り当てのユーザー変更は対象外
- ゲームパッド対応はSDL の Gamepad APIのみ使い Joystick は使わない

## 型の方針

型ごとの境界を `ui_types.h` に集約し、各所での `static_cast` の散在を避ける。

- 添字・行数・要素数は `std::size_t` (`ui::Index` / `ui::Count`)。「無効」を表す `-1` は使わず `std::optional` で表現する
- キー入力やホイール由来の相対移動量は `int` (`ui::Delta`)。添字への加算は `ui::Shift` で行う
- レイアウトと当たり判定は整数ピクセル (`SDL3::Rect` / `SDL3::Point`)。行数の計算は `ui::CountRows`、イベント座標は `ui::ToPoint` を使う
- `float` は SDL の描画 API と画像の拡大縮小だけで使う。整数からの変換は `ui::ToFloat` / `ui::ToFPoint` / `SDL3::Rect::ToFRect()` に限る
- パネルは `PanelId` 列挙型で表し、配列の添字への変換は `ToIndex` 一箇所だけにする

## 新しいタブの基準ディレクトリ

新しいタブは、操作元のタブが基準にするディレクトリを引き継ぐ。

- ファイラー: 表示中のディレクトリ
- コマンドプロンプト: そのタブのカレントディレクトリ
- テキストエディタ / 画像プレビュー: 開いているファイルの親ディレクトリ
- パスを持たないタブ: プロセスのカレントディレクトリ

- タブメニューはフォーカス中のタブではなく、右クリックしたタブを基準にする
- ファイラーのコンテキストメニューからコマンドプロンプトを開く場合は、フォルダー上ならそのフォルダー、それ以外なら表示中のディレクトリを使う
- `Ctrl+T` はアクティブなタブのメニューから開くのと同じ

## ファイラー

- ディレクトリの内容は列挙時にスナップショット化し、ソート・選択・カーソルは別状態として持つ
- `FileEntry`: 1行分。ソート用の生値(サイズ・更新日時)と表示用文字列を両方持つ
- `DirectoryModel`: カレントディレクトリ、エントリ一覧、表示行、選択(パス)、カーソル、ソート状態
- `Filer`: `DirectoryModel` を持つ描画・入力側
- 移動・名前変更は OS の排他的 rename を使い、名前が競合した場合は上書きしない
- `"."` は保持しない。`".."` は「上のディレクトリへ移動する操作」として先頭行に表示する
- 上位ディレクトリへ戻ると、移動元のディレクトリ行にカーソルを合わせる

## コマンドプロンプト

- 各プロンプトタブは独立したカレントディレクトリを持ち、ファイラーの表示とは連動しない
- 外部コマンドはタブごとにノンブロッキングで実行し、出力は届いた順に表示する(UI は待機しない)
- 同じタブでは実行中のコマンドが終わるまで次のコマンドは実行されない。別タブは並行して実行できる
- パネルの高さが変わっても表示領域の下端を維持する(最下部にいる場合は最新行に追従する)

## テキストエディタ

- 行単位のバッファを持ち、読み込み時に使われていた改行コード(LF / CRLF)で書き出す
- 改行コードが無いファイルや新規ファイルは `.bat` / `.cmd` なら CRLF、それ以外は LF とする。ステータス行に LF / CRLF を表示する
- `edit` コマンドは存在しないパスも、親ディレクトリが存在すれば新規ファイルとして開く
- 保存は元ファイルを直接上書きし、inode・所有者・ACL・拡張属性・ハードリンクを維持する

## 画像プレビュー

- 画像の読み込みは SDL3 本体の `SDL_LoadSurface` (`SDL3::Surface` コンストラクタ) に任せる
- 現行の SDL3 (3.4.2) が本体で読み込めるのは BMP と PNG のみ。`SDL_LoadJPG` は SDL 3.6.0 で追加予定のため、JPG はまだ画像として開かない
- 最新リポジトリからソースビルドした場合は JPG 対応していることを確認済み

## 文字コード

- `TextEncoding` はコードページ番号 (`unsigned int codePage`) を持つ値型。UTF-8 は 65001 として扱い、BOM 判定など UTF-8 固有の処理だけ `IsUtf8()` で分岐する
- 設定項目は `text_encoding`。`ParseTextEncoding` は `utf8` / `utf-8`、少数の別名 (`shift_jis` / `sjis`)、および数字 / `cp<番号>`(例: `932`, `cp1250`)を受け付ける。保存・セッションの正規名は `utf8` または `cp<番号>`
- `text_encoding` の既定値は `config::Current().textEncoding`(Windows: cp932、それ以外: UTF-8)。次の用途で使う
  - コマンドプロンプトの標準入出力(外部プロセス開始時に固定)
  - ファイラーのコンテキストメニューから `.bat` / `.cmd` を「エディタで開く」場合
  - `edit` コマンドで文字コード指定を省略した場合
- テキストファイルをファイラー/`open` コマンドで通常オープンする場合は UTF-8(`Tab::CreateFileTab`)。`edit --encoding <...>` で明示指定でき、`--cp932` は互換エイリアス
- 変換は `platform::DecodeCodePage/EncodeCodePage(bytes/utf8, unsigned int codePage, ...)` に集約する
  - Windows: Win32 のコードページ API をそのまま使い、`IsValidCodePage` で妥当性を確認する
  - POSIX: `iconv` は名前指定のみのため、コードページ番号から iconv 名への小さな対応表を持つ(対応表にない / `iconv_open` が開けないコードページは未対応エラー)
- エディタは読み込み時に UTF-8 へ変換して編集し、保存時に指定コードページへ戻す。表現できない文字は保存時に確認ダイアログを出し、選択時のみ `?` に置換して保存する
