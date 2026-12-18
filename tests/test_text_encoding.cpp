#include <doctest/doctest.h>

#include "text_encoding.h"
#include "platform.h"

TEST_CASE("text_encoding: UTF-8 は BOM を保持して往復する")
{
	const std::string bytes = std::string("\xEF\xBB\xBF", 3) + "hello\n";
	const auto decoded = text_encoding::DecodeText(bytes, TextEncoding::Utf8());
	REQUIRE(decoded.ok);
	CHECK(decoded.utf8Bom);
	CHECK(decoded.utf8 == "hello\n");

	const auto encoded = text_encoding::EncodeText(decoded.utf8, TextEncoding::Utf8(), decoded.utf8Bom, false);
	REQUIRE(encoded.ok);
	CHECK_FALSE(encoded.lossy);
	CHECK(encoded.bytes == bytes);
}

TEST_CASE("text_encoding: 不正な UTF-8 は厳密に失敗する")
{
	const auto decoded = text_encoding::DecodeText(std::string("a\x80", 2), TextEncoding::Utf8());
	CHECK_FALSE(decoded.ok);
	CHECK_FALSE(decoded.error.empty());
}

TEST_CASE("text_encoding: console 出力の不正バイトは置換される")
{
	// UTF-8 として不正な単独バイトは環境依存の置換文字になる。
	const auto decoded = text_encoding::DecodeConsole(std::string("A\xFF" "B", 3), TextEncoding::Utf8(), false);
#if defined(_WIN32)
	CHECK(decoded.text == std::string("A\xEF\xBF\xBD" "B"));
#else
	CHECK(decoded.text == "A?B");
#endif
	CHECK(decoded.consumed == 3);
}

TEST_CASE("text_encoding: CP932 の未対応文字は確認付きで失敗し、置換保存できる")
{
	// 「😀」は CP932 で表現できない。
	const auto strict = text_encoding::EncodeText("A😀B", TextEncoding{932}, false, false);
	CHECK_FALSE(strict.ok);
	CHECK(strict.lossy);

	const auto replaced = text_encoding::EncodeText("A😀B", TextEncoding{932}, false, true);
	REQUIRE(replaced.ok);
	CHECK(replaced.lossy);
	CHECK(replaced.bytes == "A?B");
}

TEST_CASE("text_encoding: CP932 の日本語は往復できる")
{
	// 「あ」は CP932 で 0x82 0xA0。
	const std::string cp932 = std::string("\x82\xA0", 2);
	const auto decoded = text_encoding::DecodeText(cp932, TextEncoding{932});
	if (!decoded.ok)
	{
		// 環境の iconv/変換が CP932 を持たない場合はスキップ相当。
		CHECK(decoded.error.size() > 0);
		return;
	}
	CHECK(decoded.utf8 == "\xE3\x81\x82");

	const auto encoded = text_encoding::EncodeText(decoded.utf8, TextEncoding{932}, false, false);
	REQUIRE(encoded.ok);
	CHECK_FALSE(encoded.lossy);
	CHECK(encoded.bytes == cp932);
}

TEST_CASE("text_encoding: 名前/番号の解析と表示名")
{
	TextEncoding encoding;
	CHECK(ParseTextEncoding("utf8", encoding));
	CHECK(encoding == TextEncoding::Utf8());
	CHECK(ParseTextEncoding("UTF-8", encoding));
	CHECK(encoding.IsUtf8());
	CHECK(ParseTextEncoding("932", encoding));
	CHECK(encoding.codePage == 932);
	CHECK(ParseTextEncoding("cp932", encoding));
	CHECK(encoding.codePage == 932);
	CHECK(ParseTextEncoding("shift_jis", encoding));
	CHECK(encoding.codePage == 932);
	CHECK(ParseTextEncoding("cp1250", encoding));
	CHECK(encoding.codePage == 1250);

	CHECK_FALSE(ParseTextEncoding("", encoding));
	CHECK_FALSE(ParseTextEncoding("0", encoding));
	CHECK_FALSE(ParseTextEncoding("cp", encoding));
	CHECK_FALSE(ParseTextEncoding("abc", encoding));
	CHECK_FALSE(ParseTextEncoding("cp99999999999999999999", encoding));

	CHECK(TextEncodingName(TextEncoding::Utf8()) == "utf8");
	CHECK(TextEncodingName(TextEncoding{932}) == "cp932");
	CHECK(TextEncodingName(TextEncoding{1250}) == "cp1250");
	CHECK(TextEncodingDisplayName(TextEncoding::Utf8()) == "UTF-8");
	CHECK(TextEncodingDisplayName(TextEncoding{932}) == "CP932");
	CHECK(TextEncodingDisplayName(TextEncoding{1250}) == "CP1250");
	CHECK(TextEncodingCodePage(TextEncoding{932}) == 932);
}

TEST_CASE("text_encoding: console は未完成マルチバイトを持ち越せる")
{
	// CP932「あ」(0x82 0xA0) の先頭だけが来た場合、partial では消費しない。
	const auto pending = text_encoding::DecodeConsole(std::string("\x82", 1), TextEncoding{932}, true);
	const bool cp932Supported = text_encoding::DecodeText("A", TextEncoding{932}).ok;
	if (cp932Supported)
	{
		CHECK(pending.consumed == 0);
		CHECK(pending.text.empty());
		const auto complete = text_encoding::DecodeConsole(std::string("\x82\xA0", 2), TextEncoding{932}, true);
		REQUIRE(complete.consumed == 2);
		CHECK_FALSE(complete.text.empty());
	}
	else
	{
		// この環境がCP932を扱えない場合は lenient フォールバックになる。
		CHECK(pending.consumed == 1);
	}

	// UTF-8 のマルチバイト先頭 1〜3 バイトだけが来た場合も全体を持ち越す。
	for (const std::string &prefix : {std::string("\xE3", 1), std::string("\xE3\x81", 2),
									  std::string("\xF0\x9F\x98", 3)})
	{
		const auto utf8Pending = text_encoding::DecodeConsole(prefix, TextEncoding::Utf8(), true);
		CHECK(utf8Pending.consumed == 0);
		CHECK(utf8Pending.text.empty());
	}

	// 完成済みの文字があれば、未完成の末尾だけを残す。
	const auto mixed = text_encoding::DecodeConsole(std::string("A\xE3\x81", 3), TextEncoding::Utf8(), true);
	CHECK(mixed.consumed == 1);
	CHECK(mixed.text == "A");

	const auto encoded = text_encoding::EncodeConsole("A😀B", TextEncoding{932});
	// CP932対応環境なら未対応文字は '?'、未対応環境ならUTF-8フォールバック。
	CHECK((encoded == "A?B" || encoded == "A😀B"));
}

TEST_CASE("text_encoding: UTF-8 BOM 付きCP932指定はBOMを内容として扱う")
{
	// BOM は UTF-8 のときだけ特別扱い。CP932指定では通常バイトとして扱う。
	const std::string bytes = std::string("\xEF\xBB\xBF", 3) + "A";
	const auto decoded = text_encoding::DecodeText(bytes, TextEncoding{932});
	// CP932未対応環境では失敗するので、その場合はエラーを確認する。
	if (!decoded.ok)
	{
		CHECK_FALSE(decoded.error.empty());
		return;
	}
	CHECK_FALSE(decoded.utf8Bom);
	CHECK_FALSE(decoded.utf8.empty());
}
