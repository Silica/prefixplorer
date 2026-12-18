#include <doctest/doctest.h>

#include <string>
#include <string_view>

#include "utf8.h"

TEST_CASE("UTF-8: 文字境界を前後にたどる")
{
	const std::string text = "aあb";
	REQUIRE(text.size() == 5);

	CHECK(utf8::PrevBoundary(text, 0) == 0);
	CHECK(utf8::NextBoundary(text, 0) == 1);
	CHECK(utf8::NextBoundary(text, 1) == 4);
	CHECK(utf8::NextBoundary(text, 4) == 5);
	CHECK(utf8::NextBoundary(text, 5) == 5);

	CHECK(utf8::PrevBoundary(text, 5) == 4);
	CHECK(utf8::PrevBoundary(text, 4) == 1);
	CHECK(utf8::PrevBoundary(text, 1) == 0);
}

TEST_CASE("UTF-8: 不正な継続バイト列でも前後へ進める")
{
	// 不正なバイト列でも範囲外に出ず、前後に進めることを確認する。
	const std::string broken = std::string("a") + "\x80\x80" + "b";
	std::size_t pos = 0;
	std::size_t guard = 0;
	while (pos < broken.size() && guard++ < broken.size() + 2)
	{
		const auto next = utf8::NextBoundary(broken, pos);
		REQUIRE(next > pos);
		REQUIRE(next <= broken.size());
		pos = next;
	}
	CHECK(pos == broken.size());

	pos = broken.size();
	guard = 0;
	while (pos > 0 && guard++ < broken.size() + 2)
	{
		const auto prev = utf8::PrevBoundary(broken, pos);
		REQUIRE(prev < pos);
		pos = prev;
	}
	CHECK(pos == 0);
}

TEST_CASE("UTF-8: 文字数を数える")
{
	CHECK(utf8::CharacterCount("") == 0);
	CHECK(utf8::CharacterCount("abc") == 3);
	CHECK(utf8::CharacterCount("あいう") == 3);
	CHECK(utf8::CharacterCount("aあb") == 3);
}

TEST_CASE("UTF-8: 描画幅に最も近い文字境界を返す")
{
	const std::string text = "aあb";
	const auto widthOf = [](std::string_view) { return 10; };

	CHECK(utf8::NearestBoundaryByWidth(text, 0, 0, widthOf) == 0);
	CHECK(utf8::NearestBoundaryByWidth(text, 0, 9, widthOf) == 1);
	CHECK(utf8::NearestBoundaryByWidth(text, 0, 10, widthOf) == 1);
	CHECK(utf8::NearestBoundaryByWidth(text, 0, 11, widthOf) == 1);
	CHECK(utf8::NearestBoundaryByWidth(text, 0, 19, widthOf) == 4);
	CHECK(utf8::NearestBoundaryByWidth(text, 0, 20, widthOf) == 4);
	CHECK(utf8::NearestBoundaryByWidth(text, 0, 100, widthOf) == text.size());
	CHECK(utf8::NearestBoundaryByWidth(text, text.size() + 1, 0, widthOf) == text.size());
}

TEST_CASE("UTF-8: 文字ごとに幅が異なる場合も最も近い境界を返す")
{
	const std::string text = "aあb"; // "a"(10) + "あ"(20) + "b"(10)
	const auto widthOf = [](std::string_view chunk) { return chunk.size() == 1 ? 10 : 20; };

	CHECK(utf8::NearestBoundaryByWidth(text, 0, 0, widthOf) == 0);
	CHECK(utf8::NearestBoundaryByWidth(text, 0, 10, widthOf) == 1);  // "a"
	CHECK(utf8::NearestBoundaryByWidth(text, 0, 15, widthOf) == 1);  // 10 と 30 のうち近い
	CHECK(utf8::NearestBoundaryByWidth(text, 0, 25, widthOf) == 4);  // "aあ"
	CHECK(utf8::NearestBoundaryByWidth(text, 0, 40, widthOf) == 5);  // 全体
	CHECK(utf8::NearestBoundaryByWidth(text, 1, 20, widthOf) == 4); // 途中開始
}

TEST_CASE("UTF-8: 指定幅に収める省略表示を生成する")
{
	const std::string text = "aあb";
	const auto widthOf = [](std::string_view chunk) {
		if (chunk == "…") return 10;
		if (chunk.size() == 1) return 10;
		if (chunk == "あ") return 20;
		if (chunk == "aあ") return 30;
		if (chunk == "aあb") return 40;
		return 0;
	};

	CHECK(utf8::Ellipsize(text, 40, widthOf) == text);
	CHECK(utf8::Ellipsize(text, 30, widthOf) == "a…");
	CHECK(utf8::Ellipsize(text, 21, widthOf) == "a…");
	CHECK(utf8::Ellipsize(text, 11, widthOf) == "…");
	CHECK(utf8::Ellipsize(text, 10, widthOf) == "…");
	CHECK(utf8::Ellipsize(text, 5, widthOf).empty());
	CHECK(utf8::Ellipsize(text, 0, widthOf).empty());
}
