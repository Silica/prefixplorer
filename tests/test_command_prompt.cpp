#include <doctest/doctest.h>

#include "command_prompt.h"
#include "settings.h"
#include "test_support.h"
#include "text_encoding.h"
#include <filesystem>

TEST_CASE("CommandPrompt::OutputLineAt: スクロール位置に対応する表示行を返す")
{
	CommandPrompt prompt;
	prompt.Clear();
	prompt.Print("first");
	prompt.Print("visible");
	prompt.Print("last");

	const SDL3::Rect area{10, 20, 400, 80};
	prompt.UpdateLayout(area, nullptr);
	const auto &settings = config::Current();
	const int lineHeight =
	    config::LineHeight(nullptr, settings.lineGap, settings.minLineHeight, settings.fallbackLineHeight);
	const int outputTop = area.rect.y + settings.padding;

	CHECK(prompt.OutputLineAt({15, outputTop}, area, nullptr) == "visible");
	CHECK(prompt.OutputLineAt({15, outputTop + lineHeight}, area, nullptr) == "last");
}

TEST_CASE("CommandPrompt: 出力行のリングバッファは上限を超えると最古行を捨てる")
{
	auto &settings = config::Mutable();
	const auto prevLimit = settings.outputLineLimit;
	settings.outputLineLimit = 3;

	CommandPrompt prompt;
	prompt.Clear();
	for (const char *line : {"a", "b", "c", "d", "e"}) prompt.Print(line);

	const SDL3::Rect area{10, 20, 400, 200};
	prompt.UpdateLayout(area, nullptr);
	const auto &cfg = config::Current();
	const int lineHeight =
	    config::LineHeight(nullptr, cfg.lineGap, cfg.minLineHeight, cfg.fallbackLineHeight);
	const int outputTop = area.rect.y + cfg.padding;
	auto lineAt = [&](int row) {
		return prompt.OutputLineAt({15, outputTop + row * lineHeight}, area, nullptr);
	};
	CHECK(lineAt(0) == "c");
	CHECK(lineAt(1) == "d");
	CHECK(lineAt(2) == "e");
	CHECK_FALSE(lineAt(3));

	prompt.Print("f");
	prompt.UpdateLayout(area, nullptr);
	CHECK(lineAt(0) == "d");
	CHECK(lineAt(1) == "e");
	CHECK(lineAt(2) == "f");

	settings.outputLineLimit = 2;
	prompt.Print("g");
	prompt.UpdateLayout(area, nullptr);
	CHECK(lineAt(0) == "f");
	CHECK(lineAt(1) == "g");
	CHECK_FALSE(lineAt(2));

	settings.outputLineLimit = prevLimit;
}

TEST_CASE("CommandPrompt::OutputLineAt: 出力行以外では行を返さない")
{
	CommandPrompt prompt;
	prompt.Clear();
	prompt.Print("line");

	const SDL3::Rect area{10, 20, 400, 80};
	prompt.UpdateLayout(area, nullptr);
	const auto &settings = config::Current();
	const int lineHeight =
	    config::LineHeight(nullptr, settings.lineGap, settings.minLineHeight, settings.fallbackLineHeight);
	const int outputTop = area.rect.y + settings.padding;
	const int inputY = area.rect.y + area.rect.h - lineHeight - settings.padding;

	CHECK_FALSE(prompt.OutputLineAt({area.rect.x - 1, outputTop}, area, nullptr));
	CHECK_FALSE(prompt.OutputLineAt({15, outputTop - 1}, area, nullptr));
	CHECK_FALSE(prompt.OutputLineAt({15, outputTop + lineHeight}, area, nullptr));
	CHECK_FALSE(prompt.OutputLineAt({15, inputY}, area, nullptr));
}

TEST_CASE("CommandPrompt: Tab completes filenames and directories")
{
	test_support::TempDir temp;
	std::filesystem::create_directory(temp.path() / "folder");
	test_support::WriteFile(temp.path() / "alpha.txt", "");
	test_support::WriteFile(temp.path() / "alpine.txt", "");

	CommandPrompt prompt(temp.path());
	SDL_Event text{};
	text.type = SDL_EVENT_TEXT_INPUT;
	text.text.text = "open a";
	prompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);

	SDL_Event tab{};
	tab.type = SDL_EVENT_KEY_DOWN;
	tab.key.key = SDLK_TAB;
	CHECK(prompt.HandleEvent(tab, SDL3::Rect{0, 0, 400, 200}, nullptr));
	CHECK(prompt.InputText() == "open alp");

	CommandPrompt directoryPrompt(temp.path());
	text.text.text = "open fo";
	directoryPrompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);
	directoryPrompt.HandleEvent(tab, SDL3::Rect{0, 0, 400, 200}, nullptr);
	CHECK(directoryPrompt.InputText().find("folder") != std::string::npos);
	CHECK(directoryPrompt.InputText().back() == static_cast<char>(std::filesystem::path::preferred_separator));
}

TEST_CASE("CommandPrompt: tab accepts a panel and directory")
{
	test_support::TempDir temp;
	const auto target = temp.path() / "nested" / "target directory";
	std::filesystem::create_directories(target);

	CommandPrompt prompt(temp.path());
	SDL_Event text{};
	text.type = SDL_EVENT_TEXT_INPUT;
	const auto relativeTarget = ToUtf8(std::filesystem::path("nested") / "target directory");
	const auto command = "tab -p r \"" + relativeTarget + "\"";
	text.text.text = command.c_str();
	prompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);

	SDL_Event enter{};
	enter.type = SDL_EVENT_KEY_DOWN;
	enter.key.key = SDLK_RETURN;
	const auto result = prompt.HandleEventWithResult(enter, SDL3::Rect{0, 0, 400, 200}, nullptr);

	CHECK(result.handled);
	CHECK(result.request == CommandPrompt::Request::NewPromptTab);
	CHECK(result.panelTarget == "r");
	CHECK(result.path == std::filesystem::absolute(target));
}

TEST_CASE("CommandPrompt: tab defaults to current panel and directory")
{
	test_support::TempDir temp;
	CommandPrompt prompt(temp.path());
	SDL_Event text{};
	text.type = SDL_EVENT_TEXT_INPUT;
	text.text.text = "tab";
	prompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);

	SDL_Event enter{};
	enter.type = SDL_EVENT_KEY_DOWN;
	enter.key.key = SDLK_RETURN;
	const auto result = prompt.HandleEventWithResult(enter, SDL3::Rect{0, 0, 400, 200}, nullptr);

	CHECK(result.handled);
	CHECK(result.request == CommandPrompt::Request::NewPromptTab);
	CHECK(result.panelTarget == "current");
	CHECK(result.path == std::filesystem::absolute(temp.path()));
}

TEST_CASE("CommandPrompt: open はパネル指定付きでパスを開く")
{
	test_support::TempDir temp;
	const auto file = temp.path() / "a.txt";
	test_support::WriteFile(file, "x");

	CommandPrompt prompt(temp.path());
	SDL_Event text{};
	text.type = SDL_EVENT_TEXT_INPUT;
	text.text.text = "open -p r a.txt";
	prompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);

	SDL_Event enter{};
	enter.type = SDL_EVENT_KEY_DOWN;
	enter.key.key = SDLK_RETURN;
	const auto result = prompt.HandleEventWithResult(enter, SDL3::Rect{0, 0, 400, 200}, nullptr);

	CHECK(result.request == CommandPrompt::Request::OpenPath);
	CHECK(result.panelTarget == "r");
	CHECK(result.path == std::filesystem::absolute(file));
}

TEST_CASE("CommandPrompt: open は -p の引数不足をパスとして解釈しない")
{
	test_support::TempDir temp;
	// 引数不足時に "-p" や "l" を既存ファイルとして開いてしまわないことを確認する。
	test_support::WriteFile(temp.path() / "-p", "x");
	test_support::WriteFile(temp.path() / "l", "x");

	CommandPrompt prompt(temp.path());
	SDL_Event text{};
	text.type = SDL_EVENT_TEXT_INPUT;
	text.text.text = "open -p l";
	prompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);

	SDL_Event enter{};
	enter.type = SDL_EVENT_KEY_DOWN;
	enter.key.key = SDLK_RETURN;
	const auto result = prompt.HandleEventWithResult(enter, SDL3::Rect{0, 0, 400, 200}, nullptr);

	CHECK(result.handled);
	CHECK(result.request == CommandPrompt::Request::None);
}

TEST_CASE("CommandPrompt: open は余分な引数を拒否する")
{
	test_support::TempDir temp;
	const auto file = temp.path() / "a.txt";
	test_support::WriteFile(file, "x");

	CommandPrompt prompt(temp.path());
	SDL_Event text{};
	text.type = SDL_EVENT_TEXT_INPUT;
	text.text.text = "open -p r a.txt extra.txt";
	prompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);

	SDL_Event enter{};
	enter.type = SDL_EVENT_KEY_DOWN;
	enter.key.key = SDLK_RETURN;
	const auto result = prompt.HandleEventWithResult(enter, SDL3::Rect{0, 0, 400, 200}, nullptr);

	CHECK(result.handled);
	CHECK(result.request == CommandPrompt::Request::None);
}

TEST_CASE("CommandPrompt: edit と tab は引数不足を拒否する")
{
	test_support::TempDir temp;

	CommandPrompt editPrompt(temp.path());
	SDL_Event text{};
	text.type = SDL_EVENT_TEXT_INPUT;
	text.text.text = "edit -p r";
	editPrompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);

	SDL_Event enter{};
	enter.type = SDL_EVENT_KEY_DOWN;
	enter.key.key = SDLK_RETURN;
	const auto editResult = editPrompt.HandleEventWithResult(enter, SDL3::Rect{0, 0, 400, 200}, nullptr);
	CHECK(editResult.handled);
	CHECK(editResult.request == CommandPrompt::Request::None);

	CommandPrompt tabPrompt(temp.path());
	text.text.text = "tab -p";
	tabPrompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);
	const auto tabResult = tabPrompt.HandleEventWithResult(enter, SDL3::Rect{0, 0, 400, 200}, nullptr);
	CHECK(tabResult.handled);
	CHECK(tabResult.request == CommandPrompt::Request::None);
}

TEST_CASE("CommandPrompt: edit は encoding と panel を解釈する")
{
	test_support::TempDir temp;
	const auto file = temp.path() / "a.txt";
	test_support::WriteFile(file, "x");

	CommandPrompt prompt(temp.path());
	SDL_Event text{};
	text.type = SDL_EVENT_TEXT_INPUT;
	text.text.text = "edit --encoding cp932 -p r a.txt";
	prompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);

	SDL_Event enter{};
	enter.type = SDL_EVENT_KEY_DOWN;
	enter.key.key = SDLK_RETURN;
	const auto result = prompt.HandleEventWithResult(enter, SDL3::Rect{0, 0, 400, 200}, nullptr);

	CHECK(result.request == CommandPrompt::Request::EditPath);
	CHECK(result.panelTarget == "r");
	CHECK(result.encoding == TextEncoding{932});
	CHECK(result.path == std::filesystem::absolute(file));
}

TEST_CASE("CommandPrompt: edit --cp932 互換と既定 encoding")
{
	test_support::TempDir temp;
	const auto file = temp.path() / "a.txt";
	test_support::WriteFile(file, "x");

	auto &settings = config::Mutable();
	const auto prev = settings.textEncoding;
	settings.textEncoding = TextEncoding{1250};

	CommandPrompt prompt(temp.path());
	SDL_Event text{};
	text.type = SDL_EVENT_TEXT_INPUT;
	text.text.text = "edit a.txt";
	prompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);
	SDL_Event enter{};
	enter.type = SDL_EVENT_KEY_DOWN;
	enter.key.key = SDLK_RETURN;
	auto result = prompt.HandleEventWithResult(enter, SDL3::Rect{0, 0, 400, 200}, nullptr);
	CHECK(result.request == CommandPrompt::Request::EditPath);
	CHECK(result.encoding == TextEncoding{1250});

	CommandPrompt prompt2(temp.path());
	text.text.text = "edit --cp932 a.txt";
	prompt2.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);
	result = prompt2.HandleEventWithResult(enter, SDL3::Rect{0, 0, 400, 200}, nullptr);
	CHECK(result.request == CommandPrompt::Request::EditPath);
	CHECK(result.encoding == TextEncoding{932});

	settings.textEncoding = prev;
}

TEST_CASE("CommandPrompt: edit は存在しないファイルも親ディレクトリが存在すれば受け付ける")
{
	test_support::TempDir temp;
	const auto file = temp.path() / "new.bat";

	CommandPrompt prompt(temp.path());
	SDL_Event text{};
	text.type = SDL_EVENT_TEXT_INPUT;
	text.text.text = "edit new.bat";
	prompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);

	SDL_Event enter{};
	enter.type = SDL_EVENT_KEY_DOWN;
	enter.key.key = SDLK_RETURN;
	const auto result = prompt.HandleEventWithResult(enter, SDL3::Rect{0, 0, 400, 200}, nullptr);
	CHECK(result.request == CommandPrompt::Request::EditPath);
	CHECK(result.path == std::filesystem::absolute(file));
}

TEST_CASE("CommandPrompt: edit は親ディレクトリが存在しない新規ファイルを拒否する")
{
	test_support::TempDir temp;

	CommandPrompt prompt(temp.path());
	SDL_Event text{};
	text.type = SDL_EVENT_TEXT_INPUT;
	text.text.text = "edit missing/new.txt";
	prompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);

	SDL_Event enter{};
	enter.type = SDL_EVENT_KEY_DOWN;
	enter.key.key = SDLK_RETURN;
	const auto result = prompt.HandleEventWithResult(enter, SDL3::Rect{0, 0, 400, 200}, nullptr);
	CHECK(result.request == CommandPrompt::Request::None);
}

TEST_CASE("CommandPrompt: edit は不正な encoding を拒否する")
{
	test_support::TempDir temp;
	const auto file = temp.path() / "a.txt";
	test_support::WriteFile(file, "x");

	CommandPrompt prompt(temp.path());
	SDL_Event text{};
	text.type = SDL_EVENT_TEXT_INPUT;
	text.text.text = "edit --encoding nope a.txt";
	prompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);
	SDL_Event enter{};
	enter.type = SDL_EVENT_KEY_DOWN;
	enter.key.key = SDLK_RETURN;
	const auto result = prompt.HandleEventWithResult(enter, SDL3::Rect{0, 0, 400, 200}, nullptr);
	CHECK(result.request == CommandPrompt::Request::None);
}


TEST_CASE("CommandPrompt: 単一行入力のカーソル移動/挿入/削除")
{
	CommandPrompt prompt;
	SDL_Event text{};
	text.type = SDL_EVENT_TEXT_INPUT;
	text.text.text = "ab";
	prompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);
	CHECK(prompt.InputText() == "ab");

	SDL_Event key{};
	key.type = SDL_EVENT_KEY_DOWN;
	key.key.key = SDLK_LEFT;
	prompt.HandleEventWithResult(key, SDL3::Rect{0, 0, 400, 200}, nullptr);
	text.text.text = "X";
	prompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);
	CHECK(prompt.InputText() == "aXb");

	key.key.key = SDLK_HOME;
	prompt.HandleEventWithResult(key, SDL3::Rect{0, 0, 400, 200}, nullptr);
	text.text.text = "H";
	prompt.HandleEvent(text, SDL3::Rect{0, 0, 400, 200}, nullptr);
	CHECK(prompt.InputText() == "HaXb");

	key.key.key = SDLK_END;
	prompt.HandleEventWithResult(key, SDL3::Rect{0, 0, 400, 200}, nullptr);
	key.key.key = SDLK_BACKSPACE;
	prompt.HandleEventWithResult(key, SDL3::Rect{0, 0, 400, 200}, nullptr);
	CHECK(prompt.InputText() == "HaX");

	key.key.key = SDLK_HOME;
	prompt.HandleEventWithResult(key, SDL3::Rect{0, 0, 400, 200}, nullptr);
	key.key.key = SDLK_DELETE;
	prompt.HandleEventWithResult(key, SDL3::Rect{0, 0, 400, 200}, nullptr);
	CHECK(prompt.InputText() == "aX");
}
