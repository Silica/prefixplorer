#include <doctest/doctest.h>

#include <limits>

#include "settings.h"
#include "platform.h"
#include "test_support.h"

using namespace test_support;

TEST_CASE("Settings: key=value を読み込み、不正な値は安全な範囲に丸める")
{
	TempDir temp;
	const auto file = temp.path() / "settings.txt";
	WriteFile(file,
	          "# コメント\n"
	          "font_file = font.ttf\n"
	          "font_size = 24\n"
	          "window_width = 800\n"
	          "window_height = 600\n"
	          "bottom_panel_y = 10\n"
	          "min_panel_height = 50\n"
	          "line_gap = -4\n"
	          "tab_width = 0\n"
	          "output_line_limit = 0\n"
	          "editor_max_file_bytes = 123\n"
	          "session_file = state/session.txt\n"
	          "session_autosave = false\n"
	          "session_autosave_interval_ms = 250\n"
	          "gamepad_mouse_sensitivity = 2.5\n"
	          "unknown_key = 1\n");

	config::Settings settings;
	REQUIRE(config::Load(settings, file));

	CHECK(settings.fontFile == "font.ttf");
	CHECK(settings.fontSize == 24);
	CHECK(settings.windowWidth == 800);
	CHECK(settings.windowHeight == 600);
	// min_panel_height 以上に丸める。
	CHECK(settings.bottomPanelY == 50);
	// 負の行間は 0 にする。
	CHECK(settings.lineGap == 0);
	// タブ幅は 1 以上に丸める。
	CHECK(settings.tabWidth == 1);
	// 出力行数は 1 以上に丸める。
	CHECK(settings.outputLineLimit == 1);
	CHECK(settings.editorMaxFileBytes == 123);
	CHECK(settings.sessionFile == "state/session.txt");
	CHECK_FALSE(settings.sessionAutoSave);
	CHECK(settings.sessionAutoSaveIntervalMs == 250);
	CHECK(settings.gamepadMouseSensitivity == doctest::Approx(2.5f));
}

TEST_CASE("Settings: 解析できない値は既定値のまま")
{
	TempDir temp;
	const auto file = temp.path() / "settings.txt";
	WriteFile(file,
	          "font_size = abc\n"
	          "window_width = 1\n"
	          "window_height = 0\n"
	          "tab_width = 99\n");

	config::Settings settings;
	REQUIRE(config::Load(settings, file));

	CHECK(settings.fontSize == config::Settings{}.fontSize);
	CHECK(settings.windowWidth == 320);
	CHECK(settings.windowHeight == 240);
	CHECK(settings.tabWidth == 16);
	CHECK(settings.sessionAutoSaveIntervalMs == 30000);
}

TEST_CASE("Settings: 上限側も丸め、未指定項目は既定値を維持する")
{
	TempDir temp;
	const auto file = temp.path() / "settings.txt";
	WriteFile(file,
	          "window_width = 500\n"
	          "window_height = 400\n"
	          "bottom_panel_y = 9999\n"
	          "min_panel_height = 60\n"
	          "font_size = 999\n"
	          "undo_limit = 77\n");

	config::Settings settings;
	REQUIRE(config::Load(settings, file));

	CHECK(settings.windowWidth == 500);
	CHECK(settings.windowHeight == 400);
	CHECK(settings.minPanelHeight == 60);
	// 表示上限 (windowHeight - minPanelHeight) に丸める。
	CHECK(settings.bottomPanelY == 340);
	CHECK(settings.fontSize == 72);
	CHECK(settings.undoLimit == 77);
	// 未指定項目は既定値のまま。
	CHECK(settings.lineGap == config::Settings{}.lineGap);
	CHECK(settings.textCacheMaxEntries == config::Settings{}.textCacheMaxEntries);
	CHECK(settings.textCacheMaxBytes == config::Settings{}.textCacheMaxBytes);
}

TEST_CASE("Settings: 重複キーは後の値が優先され、コメント/空白を無視する")
{
	TempDir temp;
	const auto file = temp.path() / "settings.txt";
	WriteFile(file,
	          "font_size = 20\n"
	          "font_size = 30 # 上書き\n"
	          "   # コメントだけの行\n"
	          "font_file =    my font.ttf   \n"
	          "broken line\n");

	config::Settings settings;
	REQUIRE(config::Load(settings, file));
	CHECK(settings.fontSize == 30);
	CHECK(settings.fontFile == "my font.ttf");
}

TEST_CASE("Settings: Normalize が異常値を安全な範囲へ丸める")
{
	config::Settings settings;
	settings.fontSize = 0;
	settings.windowWidth = 1;
	settings.windowHeight = 1;
	settings.minPanelHeight = 999;
	settings.bottomPanelY = -10;
	settings.lineGap = -1;
	settings.minLineHeight = 0;
	settings.fallbackLineHeight = 0;
	settings.tabWidth = 999;
	settings.outputLineLimit = 0;
	settings.editorMaxFileBytes = 0;
	settings.sessionAutoSaveIntervalMs = 1;
	settings.gamepadMouseSensitivity = 99.0f;
	settings.Normalize();

	CHECK(settings.fontSize == 1);
	CHECK(settings.windowWidth == 320);
	CHECK(settings.windowHeight == 240);
	CHECK(settings.minPanelHeight == 240);
	CHECK(settings.bottomPanelY == 240);
	CHECK(settings.lineGap == 0);
	CHECK(settings.minLineHeight == 1);
	CHECK(settings.fallbackLineHeight == 1);
	CHECK(settings.tabWidth == 16);
	CHECK(settings.outputLineLimit == 1);
	CHECK(settings.editorMaxFileBytes == 1);
	CHECK(settings.sessionAutoSaveIntervalMs == 100);
	CHECK(settings.gamepadMouseSensitivity == 10.0f);
}

TEST_CASE("Settings: outputLineLimit の上限を ptrdiff_t 範囲に丸める")
{
	config::Settings settings;
	settings.outputLineLimit = std::numeric_limits<std::size_t>::max();
	settings.Normalize();
	CHECK(settings.outputLineLimit ==
	      static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max()));
}

TEST_CASE("Settings: ファイルが無い場合は既定値のまま")
{
	TempDir temp;
	config::Settings settings;
	CHECK_FALSE(config::Load(settings, temp.path() / "missing.txt"));
	CHECK(settings.fontSize == config::Settings{}.fontSize);
	CHECK(settings.windowWidth == config::Settings{}.windowWidth);
}

TEST_CASE("Settings: 現在値をファイルへ保存して再読み込みできる")
{
	TempDir temp;
	const auto file = temp.path() / "settings.txt";
	config::Settings expected;
	expected.fontFile = "my font.ttf";
	expected.fontSize = 21;
	expected.windowWidth = 1280;
	expected.windowHeight = 800;
	expected.bottomPanelY = 520;
	expected.filerTypeColumnWidth = 88;
	expected.textCacheMaxEntries = 128;
	expected.undoByteLimit = 1024 * 1024;
	expected.sessionFile = "state/session.txt";
	expected.sessionAutoSave = false;
	expected.sessionAutoSaveIntervalMs = 2500;
	expected.gamepadMouseSensitivity = 1.75f;
	expected.Normalize();

	REQUIRE(config::Save(expected, file));

	config::Settings loaded;
	REQUIRE(config::Load(loaded, file));
	CHECK(loaded.fontFile == expected.fontFile);
	CHECK(loaded.fontSize == expected.fontSize);
	CHECK(loaded.windowWidth == expected.windowWidth);
	CHECK(loaded.windowHeight == expected.windowHeight);
	CHECK(loaded.bottomPanelY == expected.bottomPanelY);
	CHECK(loaded.filerTypeColumnWidth == expected.filerTypeColumnWidth);
	CHECK(loaded.textCacheMaxEntries == expected.textCacheMaxEntries);
	CHECK(loaded.undoByteLimit == expected.undoByteLimit);
	CHECK(loaded.sessionFile == expected.sessionFile);
	CHECK(loaded.sessionAutoSave == expected.sessionAutoSave);
	CHECK(loaded.sessionAutoSaveIntervalMs == expected.sessionAutoSaveIntervalMs);
	CHECK(loaded.gamepadMouseSensitivity == doctest::Approx(expected.gamepadMouseSensitivity));
}

TEST_CASE("Settings: text_encoding を読み込み、未指定時はプラットフォーム既定値")
{
	TempDir temp;
	const auto file = temp.path() / "settings.txt";
	WriteFile(file,
	          "text_encoding = cp932\n");

	config::Settings settings;
	REQUIRE(config::Load(settings, file));
	CHECK(settings.textEncoding == TextEncoding{932});

	WriteFile(file,
	          "text_encoding = 1250\n");
	config::Settings cp1250;
	REQUIRE(config::Load(cp1250, file));
	CHECK(cp1250.textEncoding == TextEncoding{1250});

	WriteFile(file,
	          "font_size = 20\n");
	config::Settings fallback;
	REQUIRE(config::Load(fallback, file));
	CHECK(fallback.textEncoding == platform::DefaultTextEncoding());
}

TEST_CASE("Settings: 不正な text_encoding は既定値のまま")
{
	TempDir temp;
	const auto file = temp.path() / "settings.txt";
	WriteFile(file,
	          "text_encoding = nope\n");

	config::Settings settings;
	REQUIRE(config::Load(settings, file));
	CHECK(settings.textEncoding == config::Settings{}.textEncoding);
}

TEST_CASE("Settings: text_encoding を保存して再読み込みできる")
{
	TempDir temp;
	const auto file = temp.path() / "settings.txt";
	config::Settings expected;
	expected.textEncoding = TextEncoding{932};
	expected.Normalize();
	REQUIRE(config::Save(expected, file));
	const auto saved = ReadFile(file);
	CHECK(saved.find("text_encoding=cp932") != std::string::npos);

	config::Settings loaded;
	REQUIRE(config::Load(loaded, file));
	CHECK(loaded.textEncoding == TextEncoding{932});

	expected.textEncoding = TextEncoding{1250};
	REQUIRE(config::Save(expected, file));
	config::Settings loaded1250;
	REQUIRE(config::Load(loaded1250, file));
	CHECK(loaded1250.textEncoding == TextEncoding{1250});
}
