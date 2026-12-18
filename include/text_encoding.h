#pragma once

#include <string>
#include <string_view>

// エディタと外部コマンドが扱う文字コード。
// 自動判定はせず、呼び出し側が明示したコードページだけを使う。
// codePage は 65001(UTF-8) / 932(CP932) などの Windows コードページ番号。
// POSIX でも同じ番号を受け取り、内部で iconv 名へ対応付ける。
struct TextEncoding
{
	unsigned int codePage = 65001;

	constexpr bool IsUtf8() const { return codePage == 65001; }
	static constexpr TextEncoding Utf8() { return {65001}; }

	friend constexpr bool operator==(TextEncoding a, TextEncoding b) { return a.codePage == b.codePage; }
	friend constexpr bool operator!=(TextEncoding a, TextEncoding b) { return !(a == b); }
};

// 設定ファイルやセッションファイルに書く名前/番号 ("utf8" / "cp932" / "932")。
bool ParseTextEncoding(std::string_view text, TextEncoding &encoding);
std::string TextEncodingName(TextEncoding encoding);
std::string TextEncodingDisplayName(TextEncoding encoding);
unsigned int TextEncodingCodePage(TextEncoding encoding);

namespace text_encoding
{
struct DecodeResult
{
	std::string utf8;
	TextEncoding encoding = TextEncoding::Utf8();
	bool utf8Bom = false;
	bool ok = false;
	std::string error;
};

// bytes を指定コードページから UTF-8 へ変換する。UTF-8 BOM は取り除いて記録する。
DecodeResult DecodeText(std::string_view bytes, TextEncoding encoding);

struct EncodeResult
{
	std::string bytes;
	bool ok = false;
	// 指定コードページで表現できない文字があり、'?' に置き換えた（または置き換える必要がある）。
	bool lossy = false;
	std::string error;
};

// UTF-8 を指定コードページへ変換する。replaceUnencodable が false の場合、
// 表現できない文字があれば ok=false / lossy=true を返し、bytes は空のままにする。
EncodeResult EncodeText(std::string_view utf8, TextEncoding encoding, bool utf8Bom, bool replaceUnencodable);

struct ConsoleDecode
{
	std::string text;
	// 入力の先頭から何バイトを消費したか。partial 時に末尾の未完成
	// マルチバイト文字を次回へ持ち越すために使う。
	std::size_t consumed = 0;
};

// 外部コマンドの出力。partial は行が途中で切れている可能性を示す。
ConsoleDecode DecodeConsole(std::string_view bytes, TextEncoding encoding, bool partial);

// 外部コマンドの入力。表現できない文字は '?' にする。
std::string EncodeConsole(std::string_view utf8, TextEncoding encoding);
} // namespace text_encoding
