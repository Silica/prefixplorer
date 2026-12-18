#include <doctest/doctest.h>

#include "single_line_input.h"

TEST_CASE("SingleLineInput: insert/filter/move/delete")
{
	SingleLineInput input;
	CHECK(input.Empty());
	CHECK(input.Caret() == 0);

	CHECK(input.Insert("ab"));
	CHECK(input.Text() == "ab");
	CHECK(input.Caret() == 2);

	input.MoveLeft();
	CHECK(input.Caret() == 1);
	CHECK(input.Insert("Z"));
	CHECK(input.Text() == "aZb");
	CHECK(input.Caret() == 2);

	CHECK(input.DeleteBackward());
	CHECK(input.Text() == "ab");
	CHECK(input.Caret() == 1);

	CHECK(input.DeleteForward());
	CHECK(input.Text() == "a");
	CHECK(input.Caret() == 1);

	input.MoveHome();
	CHECK(input.Caret() == 0);
	input.MoveEnd();
	CHECK(input.Caret() == 1);
}

TEST_CASE("SingleLineInput: 制御文字と改行を除外する")
{
	SingleLineInput input;
	CHECK_FALSE(input.Insert("\n\t\r"));
	CHECK(input.Text().empty());

	CHECK(input.Insert("a\nb\tc"));
	CHECK(input.Text() == "abc");
}

TEST_CASE("SingleLineInput: UTF-8 境界で移動・削除する")
{
	SingleLineInput input;
	REQUIRE(input.Insert("aあb"));
	CHECK(input.Caret() == input.Text().size());

	input.MoveLeft(); // before b
	CHECK(input.Caret() == std::string("aあ").size());
	input.MoveLeft(); // before あ
	CHECK(input.Caret() == std::string("a").size());

	CHECK(input.DeleteForward()); // delete あ
	CHECK(input.Text() == "ab");
	CHECK(input.Caret() == std::string("a").size());

	CHECK_FALSE(input.DeleteBackward() == false); // delete a
	CHECK(input.Text() == "b");
	CHECK(input.Caret() == 0);
}

TEST_CASE("SingleLineInput: SetText/Replace/Clear")
{
	SingleLineInput input;
	input.SetText("hello", true);
	CHECK(input.Text() == "hello");
	CHECK(input.Caret() == 5);

	CHECK(input.Replace(1, 4, "i"));
	CHECK(input.Text() == "hio");
	CHECK(input.Caret() == 2);

	input.Clear();
	CHECK(input.Empty());
	CHECK(input.Caret() == 0);
	CHECK(input.ScrollX() == 0);
}

TEST_CASE("SingleLineInput: クリック位置からキャレットを決める (ASCII fallback幅)")
{
	SingleLineInput input;
	input.SetText("abcd", true);
	// TextWidth fallback is 8px per char when font is null.
	input.MoveCaretToLocalX(0, nullptr);
	CHECK(input.Caret() == 0);
	input.MoveCaretToLocalX(7, nullptr);
	CHECK(input.Caret() == 1);
	input.MoveCaretToLocalX(17, nullptr);
	CHECK(input.Caret() == 2);
	input.MoveCaretToLocalX(100, nullptr);
	CHECK(input.Caret() == 4);
}

TEST_CASE("SingleLineInput: 横スクロールでキャレットを可視化する")
{
	SingleLineInput input;
	input.SetText("abcdefghij", true); // 10 chars * 8px = 80px
	input.EnsureCaretVisible(nullptr, 24, 0);
	CHECK(input.CaretX(nullptr) <= 24);
	CHECK(input.ScrollX() > 0);

	input.MoveHome();
	input.EnsureCaretVisible(nullptr, 24, 0);
	CHECK(input.ScrollX() == 0);
	CHECK(input.CaretX(nullptr) == 0);
}
