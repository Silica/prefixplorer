#pragma once

#include <cstddef>
#include <filesystem>
#include <string>

#include "SDL3-wrapper/SDL3_ttf.h"

#include "platform.h"

// アプリ全体で使用する設定。
// すべてのフィールドが「設定ファイルに項目が無いときの既定値」でもある。
namespace config
{
inline constexpr const char *defaultFileName = "settings.txt";
inline constexpr std::size_t defaultTextCacheEntries = 512;
inline constexpr std::size_t defaultTextCacheBytes = 32u * 1024u * 1024u;
inline constexpr std::size_t defaultEditorMaxFileBytes = 32u * 1024u * 1024u;
inline constexpr bool defaultSessionAutoSave = true;
inline constexpr std::size_t defaultSessionAutoSaveIntervalMs = 30000;
inline const TextEncoding defaultTextEncoding = platform::DefaultTextEncoding();

struct Settings
{
	// フォント。空なら実行ファイル / カレントディレクトリの ttf を自動で探す。
	std::string fontFile;
	int fontSize = 15;

	// ウインドウ / パネル
	int windowWidth = 1100;
	int windowHeight = 700;
	int bottomPanelY = 460;
	int minPanelHeight = 40;

	// 行の高さ: フォントの GetLineSkip() + lineGap。
	// 下限は minLineHeight、フォントが無い場合は fallbackLineHeight。
	int lineGap = 2;
	int minLineHeight = 16;
	int fallbackLineHeight = 18;

	// 余白・見た目の高さ
	int padding = 6;
	int tabBarPadding = 6;
	int tabBarMinHeight = 20;
	int statusPadding = 6;
	int statusMinHeight = 20;
	int statusFallbackHeight = 24;
	int menuItemPadding = 6;
	int menuMinItemHeight = 18;
	int menuFallbackItemHeight = 20;

	// ファイラー詳細表示のレイアウト。列幅・余白はフォントサイズに合わせて調整できる。
	int filerHeaderExtra = 4;
	int filerNameInset = 6;
	int filerRightInset = 8;
	int filerSizeColumnWidth = 60;
	int filerDateColumnWidth = 130;
	int filerTypeColumnWidth = 72;
	int filerDetailsMinWidth = 300;
	int filerHeaderTextInsetY = 2;
	int filerRowTextInsetY = 1;

	// キャッシュ / 履歴の上限
	std::size_t textCacheMaxEntries = defaultTextCacheEntries;
	std::size_t textCacheMaxBytes = defaultTextCacheBytes;
	std::size_t undoLimit = 100;
	std::size_t undoByteLimit = 4u * 1024u * 1024u;
	std::size_t tabWidth = 4;
	std::size_t outputLineLimit = 1000;
	// エディタが一度に読み込むファイルサイズの上限。超えるファイルは開かない。
	std::size_t editorMaxFileBytes = defaultEditorMaxFileBytes;

	// エディタと外部コマンドの標準入出力の文字コード。
	// コマンド実行時は開始時点の値を固定して使う。
	TextEncoding textEncoding = defaultTextEncoding;

	// セッション保存先と自動保存。
	std::string sessionFile;
	bool sessionAutoSave = defaultSessionAutoSave;
	std::size_t sessionAutoSaveIntervalMs = defaultSessionAutoSaveIntervalMs;

	// 左スティックによるマウス移動の感度倍率。
	float gamepadMouseSensitivity = 1.0f;

	// 不正な値で描画や計算が壊れないようにする。
	void Normalize();
};

// key=value 形式の設定ファイルを読み込む。未知の項目は無視し、不正な値は安全な範囲に丸める。
// 戻り値はファイルを開けたかどうか（開けなければ既定値のまま）。
bool Load(Settings &settings, const std::filesystem::path &path);
// すべての設定値を書き出す。ファイルを開けない場合は false。
bool Save(const Settings &settings, const std::filesystem::path &path);

// 関数内 static にして初期化順を気にせずどこからでも読めるようにする。
Settings &Mutable();
const Settings &Current();
void Apply(Settings value);

// 各パネルで共通の行高さ計算。フォントが無い場合は fallback を使う。
int LineHeight(SDL3::TTF::Font *font, int extra, int minHeight, int fallback);
} // namespace config
