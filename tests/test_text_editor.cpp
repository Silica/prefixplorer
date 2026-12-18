#include <doctest/doctest.h>

#include <filesystem>
#include <system_error>

#include "test_support.h"
#include "text_editor.h"
#include "text_encoding.h"

using namespace test_support;

TEST_CASE("TextEditor: 読み込みに失敗したファイルは編集できない")
{
	TempDir temp;
	TextEditor editor;
	CHECK_FALSE(editor.Open(temp.path() / "missing" / "file.txt"));
	CHECK_FALSE(editor.IsLoaded());
	CHECK_FALSE(editor.Error().empty());
	CHECK_FALSE(editor.PerformAction(Action::Paste));

	SDL_Event event{};
	event.type = SDL_EVENT_TEXT_INPUT;
	CHECK_FALSE(editor.HandleEvent(event, {}, nullptr).handled);
	CHECK_FALSE(editor.IsModified());
	CHECK_FALSE(editor.Save());
}

TEST_CASE("TextEditor: 存在しないファイルは親ディレクトリが存在すれば新規作成できる")
{
	TempDir temp;
	const auto path = temp.path() / "new.txt";
	TextEditor editor;
	REQUIRE(editor.Open(path, TextEncoding::Utf8(), true));
	CHECK(editor.IsLoaded());
	CHECK(editor.IsModified());

	SDL_Event event{};
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.text = "hello";
	editor.HandleEvent(event, {}, nullptr);
	REQUIRE(editor.Save());
	CHECK(ReadFile(path) == "hello");
}

TEST_CASE("TextEditor: 新規の .bat は CRLF で書き出される")
{
	TempDir temp;
	const auto path = temp.path() / "new.bat";
	TextEditor editor;
	REQUIRE(editor.Open(path, TextEncoding::Utf8(), true));

	SDL_Event event{};
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.text = "@echo off\r\n";
	editor.HandleEvent(event, {}, nullptr);
	REQUIRE(editor.Save());
	CHECK(ReadFile(path) == "@echo off\r\n");
}

TEST_CASE("TextEditor: 保存は元ファイルを直接上書きし、ハードリンクを維持する")
{
	TempDir temp;
	const auto path = temp.path() / "a.txt";
	WriteFile(path, "old");
	const auto link = temp.path() / "link.txt";
	std::error_code linkEc;
	std::filesystem::create_hard_link(path, link, linkEc);

	TextEditor editor;
	REQUIRE(editor.Open(path));
	REQUIRE(editor.PerformAction(Action::SelectAll));

	SDL_Event event{};
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.text = "new";
	editor.HandleEvent(event, {}, nullptr);

	REQUIRE(editor.IsModified());
	REQUIRE(editor.Save());
	CHECK_FALSE(editor.IsModified());
	CHECK(ReadFile(path) == "new");
	if (!linkEc) CHECK(ReadFile(link) == "new");
}

TEST_CASE("TextEditor: 保存後の Undo/Redo で変更状態が保存内容と一致する")
{
	TempDir temp;
	const auto path = temp.path() / "undo_save.txt";
	WriteFile(path, "old");

	TextEditor editor;
	REQUIRE(editor.Open(path));
	REQUIRE(editor.PerformAction(Action::SelectAll));
	SDL_Event event{};
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.text = "new";
	editor.HandleEvent(event, {}, nullptr);
	REQUIRE(editor.IsModified());
	REQUIRE(editor.Save());
	CHECK_FALSE(editor.IsModified());
	CHECK(ReadFile(path) == "new");

	REQUIRE(editor.Undo());
	CHECK(editor.IsModified());
	REQUIRE(editor.Redo());
	CHECK_FALSE(editor.IsModified());
}

TEST_CASE("TextEditor: UTF-8 BOM を保持して保存できる")
{
	TempDir temp;
	const auto path = temp.path() / "bom.txt";
	WriteFile(path, std::string("\xEF\xBB\xBF", 3) + "hello\n");

	TextEditor editor;
	REQUIRE(editor.Open(path, TextEncoding::Utf8()));
	CHECK(editor.IsLoaded());
	CHECK(editor.Utf8Bom());
	CHECK(editor.Encoding() == TextEncoding::Utf8());

	// 変更なしでも保存経路を確認するため1文字足して戻す。
	CHECK(editor.PerformAction(Action::SelectAll));
	SDL_Event event{};
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.text = "hello\n";
	editor.HandleEvent(event, {}, nullptr);
	REQUIRE(editor.Save());
	CHECK(ReadFile(path) == std::string("\xEF\xBB\xBF", 3) + "hello\n");
}

TEST_CASE("TextEditor: CP932 指定で読み込み・保存できる")
{
	// 「あ」= 0x82 0xA0 (CP932) / 0xE3 0x81 0x82 (UTF-8)
	TempDir temp;
	const auto path = temp.path() / "cp932.txt";
	WriteFile(path, std::string("\x82\xA0\r\n", 4));

	TextEditor editor;
	const bool opened = editor.Open(path, TextEncoding{932});
	if (!opened)
	{
		// この環境がCP932を扱えない場合はスキップ相当。
		CHECK_FALSE(editor.Error().empty());
		return;
	}
	CHECK(editor.IsLoaded());
	CHECK(editor.Encoding().codePage == 932);
	REQUIRE(editor.Save());
	CHECK(ReadFile(path) == std::string("\x82\xA0\r\n", 4));
}

TEST_CASE("TextEditor: ダブルクリックで単語を選択し、トリプルクリックで行を選択する")
{
	TempDir temp;
	const auto path = temp.path() / "clicks.txt";
	WriteFile(path, "first\nsecond line\nthird\n");

	TextEditor editor;
	REQUIRE(editor.Open(path));
	const SDL3::Rect area{0, 0, 400, 200};

	const auto click = [&](int x, int y, Uint8 clicks) {
		SDL_Event event{};
		event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
		event.button.button = SDL_BUTTON_LEFT;
		event.button.clicks = clicks;
		event.button.x = static_cast<float>(x);
		event.button.y = static_cast<float>(y);
		CHECK(editor.HandleEvent(event, area, nullptr).handled);
	};
	const auto type = [&](const char *text) {
		SDL_Event event{};
		event.type = SDL_EVENT_TEXT_INPUT;
		event.text.text = text;
		CHECK(editor.HandleEvent(event, area, nullptr).handled);
	};

	// 2行目の "line" をダブルクリック相当で選択して置換する。
	// フォントなしの幅は1バイト8px、行の高さは18px、余白は6px。
	click(6 + 8 * 8, 6 + 18 + 9, 2);
	type("word");
	REQUIRE(editor.Save());
	CHECK(ReadFile(path) == "first\nsecond word\nthird\n");

	// 3行目をトリプルクリック相当で行全体選択して置換する。
	click(20, 6 + 18 * 2 + 9, 3);
	type("done");
	REQUIRE(editor.Save());
	CHECK(ReadFile(path) == "first\nsecond word\ndone\n");
}

TEST_CASE("TextEditor: ダブルクリックは単語以外の位置では1文字を選択する")
{
	TempDir temp;
	const auto path = temp.path() / "punct.txt";
	WriteFile(path, "ab ! cd\n");

	TextEditor editor;
	REQUIRE(editor.Open(path));
	const SDL3::Rect area{0, 0, 400, 200};

	SDL_Event click{};
	click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
	click.button.button = SDL_BUTTON_LEFT;
	click.button.clicks = 2;
	click.button.x = static_cast<float>(6 + 8 * 3);
	click.button.y = static_cast<float>(6 + 9);
	CHECK(editor.HandleEvent(click, area, nullptr).handled);

	SDL_Event input{};
	input.type = SDL_EVENT_TEXT_INPUT;
	input.text.text = "X";
	CHECK(editor.HandleEvent(input, area, nullptr).handled);
	REQUIRE(editor.Save());
	CHECK(ReadFile(path) == "ab X cd\n");
}

TEST_CASE("TextEditor: CP932 で未対応文字は確認付きで置換保存できる")
{
	TempDir temp;
	const auto path = temp.path() / "emoji_cp932.txt";
	// CP932として有効なASCIIファイルを用意。
	WriteFile(path, "AB");

	TextEditor editor;
	const bool opened = editor.Open(path, TextEncoding{932});
	if (!opened)
	{
		// CP932 を扱えない環境ではスキップ相当。
		CHECK_FALSE(editor.Error().empty());
		return;
	}
	CHECK(editor.PerformAction(Action::SelectAll));
	SDL_Event ev{};
	ev.type = SDL_EVENT_TEXT_INPUT;
	ev.text.text = "A😀B";
	editor.HandleEvent(ev, {}, nullptr);

	CHECK_FALSE(editor.Save());
	CHECK(editor.NeedsEncodingConfirmation());
	REQUIRE(editor.SaveReplacingUnencodable());
	CHECK_FALSE(editor.NeedsEncodingConfirmation());
	CHECK_FALSE(editor.IsModified());
	CHECK(ReadFile(path) == "A?B");
}
