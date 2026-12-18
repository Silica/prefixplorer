#pragma once

#include <chrono>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "text_encoding.h"

// OS 固有の処理をアプリコードから切り離すための境界。
// このヘッダには OS の型やヘッダを持ち込まない。
// 実装は platform_windows.cpp / platform_posix.cpp に置き、
// CMake でビルド対象のプラットフォームだけをコンパイルする。
namespace platform
{
// シェル経由で 1 つのコマンド行を実行するための起動情報。
// Windows では command_line を CreateProcess にそのまま渡し、
// それ以外では arguments を exec 系へ渡す。
struct ShellCommand
{
	std::vector<std::string> arguments;
	std::string command_line;
};

ShellCommand MakeShellCommand(std::string_view command);

// コマンドの標準入力へ送る改行。
const char *LineEnding();

// コードページ変換。codePage は 65001 (UTF-8) / 932 (CP932) など。
// DecodeCodePage は bytes を UTF-8 へ、EncodeCodePage は UTF-8 を codePage へ変換する。
// strict が true のときは不正なバイト列をエラーにする。
// replaceUnencodable が true のときは変換できない文字を '?' にして lossy を立てる。
// supported が false のときは、この実行環境がそのコードページを扱えない。
struct TextConversion
{
	std::string text;
	bool ok = false;
	bool lossy = false;
	bool supported = true;
};

TextConversion DecodeCodePage(std::string_view bytes, unsigned int codePage, bool strict = true);
TextConversion EncodeCodePage(std::string_view utf8, unsigned int codePage, bool replaceUnencodable = false);

// Windows では GetACP() / GetConsoleOutputCP()。POSIX では UTF-8。
unsigned int SystemAnsiCodePage();
unsigned int ConsoleCodePage();

// 設定ファイルに項目が無いときの文字コード既定値。
// Windows は従来の設定互換のため CP932、POSIX は UTF-8。
TextEncoding DefaultTextEncoding();

// time_t をローカル時刻へ変換する。失敗時は false を返す。
bool LocalTime(std::time_t time, std::tm &out);

// パスの属性を1回の stat 系呼び出しでまとめて取得する。
// シンボリックリンクは isSymlink を立て、リンク先の属性も取得できれば
// isDirectory / isRegularFile / size / modifiedTime に反映する。
// 取得自体に失敗した場合は false を返し、attributes は初期値のままにする。
struct FileAttributes
{
	bool isSymlink = false;
	bool isDirectory = false;
	bool isRegularFile = false;
	bool hasSize = false;
	std::uintmax_t size = 0;
	bool hasModifiedTime = false;
	std::filesystem::file_time_type modifiedTime{};
};

bool InspectPath(const std::filesystem::path &path, FileAttributes &attributes);

// 宛先が存在する場合は上書きせずに失敗する rename。
// 移動先の名前競合チェックと rename の間に入り込む競合を防ぐ。
enum class RenameStatus
{
	Ok,
	DestinationExists,
	CrossDevice,
	Failed,
};

struct RenameResult
{
	RenameStatus status = RenameStatus::Failed;
	std::string error;
};

RenameResult RenameNoReplace(const std::filesystem::path &from, const std::filesystem::path &to);
} // namespace platform
