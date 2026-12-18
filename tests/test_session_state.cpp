#include <doctest/doctest.h>

#include <fstream>

#include "path_util.h"
#include "session_state.h"
#include "tab.h"
#include "test_support.h"

using namespace test_support;

TEST_CASE("session: パネルごとのタブ種別・パス・アクティブ番号を保存して復元")
{
	TempDir temp;
	const auto file = temp.path() / "session.txt";
	session::State expected;
	expected[0].activeTab = 1;
	expected[0].tabs = {
	    {session::TabKind::Filer, PathFromUtf8("/tmp/フォルダ")},
	    {session::TabKind::Editor, PathFromUtf8("/tmp/a\tb.txt")},
	};
	expected[1].tabs = {{session::TabKind::ImagePreview, temp.path() / PathFromUtf8("画像.png")}};
	expected[2].tabs = {{session::TabKind::CommandPrompt, temp.path()}};

	std::string error;
	REQUIRE(session::Save(expected, file, error));

	session::State actual;
	REQUIRE(session::Load(actual, file, error));
	REQUIRE(actual.size() == expected.size());
	for (std::size_t panel = 0; panel < expected.size(); ++panel)
	{
		CHECK(actual[panel].activeTab == expected[panel].activeTab);
		REQUIRE(actual[panel].tabs.size() == expected[panel].tabs.size());
		for (std::size_t tab = 0; tab < expected[panel].tabs.size(); ++tab)
		{
			CHECK(actual[panel].tabs[tab].kind == expected[panel].tabs[tab].kind);
			CHECK(actual[panel].tabs[tab].path == expected[panel].tabs[tab].path);
			CHECK(actual[panel].tabs[tab].encoding == expected[panel].tabs[tab].encoding);
		}
	}
}

TEST_CASE("session: 壊れたデータを部分的な状態として読み込まない")
{
	TempDir temp;
	const auto file = temp.path() / "session.txt";
	WriteFile(file, "PREFIX_EXPLORER_SESSION 1\nP 0 0 1\nT X 00\n");

	session::State state;
	state[0].tabs = {{session::TabKind::Filer, temp.path()}};
	const auto before = state[0].tabs;
	std::string error;
	CHECK_FALSE(session::Load(state, file, error));
	CHECK_FALSE(error.empty());
	CHECK(state[0].tabs[0].path == before[0].path);
}

TEST_CASE("session: v1 形式は encoding なしを UTF-8 として読む")
{
	TempDir temp;
	const auto file = temp.path() / "session.txt";
	// v1: T <kind> <hex-path> （encoding フィールドなし）
	WriteFile(file,
	          "PREFIX_EXPLORER_SESSION 1\n"
	          "P 0 0 1\n"
	          "T E 2f746d702f612e747874\n"
	          "P 1 0 1\n"
	          "T F 2f746d70\n"
	          "P 2 0 1\n"
	          "T C 2f746d70\n");

	session::State state;
	std::string error;
	REQUIRE(session::Load(state, file, error));
	CHECK(state[0].tabs[0].kind == session::TabKind::Editor);
	CHECK(state[0].tabs[0].encoding == TextEncoding::Utf8());
	CHECK(ToUtf8(state[0].tabs[0].path) == "/tmp/a.txt");
}

TEST_CASE("session: v2 形式は encoding を保存して復元する")
{
	TempDir temp;
	const auto file = temp.path() / "session.txt";
	session::State expected;
	expected[0].activeTab = 0;
	expected[0].tabs = {{session::TabKind::Editor, PathFromUtf8("/tmp/cp932.bat"), TextEncoding{932}}};
	expected[1].tabs = {{session::TabKind::Editor, PathFromUtf8("/tmp/utf8.txt"), TextEncoding::Utf8()}};
	expected[2].tabs = {{session::TabKind::CommandPrompt, temp.path(), TextEncoding::Utf8()}};

	std::string error;
	REQUIRE(session::Save(expected, file, error));
	const auto text = ReadFile(file);
	CHECK(text.find("PREFIX_EXPLORER_SESSION 2") == 0);
	CHECK(text.find(" cp932\n") != std::string::npos);

	session::State actual;
	REQUIRE(session::Load(actual, file, error));
	CHECK(actual[0].tabs[0].encoding == TextEncoding{932});
	CHECK(actual[1].tabs[0].encoding == TextEncoding::Utf8());
}

TEST_CASE("session: v2 形式の不正な encoding は失敗する")
{
	TempDir temp;
	const auto file = temp.path() / "session.txt";
	WriteFile(file,
	          "PREFIX_EXPLORER_SESSION 2\n"
	          "P 0 0 1\n"
	          "T E 2f746d702f612e747874 nope\n"
	          "P 1 0 1\n"
	          "T F 2f746d70 utf8\n"
	          "P 2 0 1\n"
	          "T C 2f746d70 utf8\n");

	session::State state;
	std::string error;
	CHECK_FALSE(session::Load(state, file, error));
	CHECK_FALSE(error.empty());
}

TEST_CASE("session: v2 形式の encoding 欠落/余分トークンは失敗する")
{
	TempDir temp;
	const auto missing = temp.path() / "missing.txt";
	WriteFile(missing,
	          "PREFIX_EXPLORER_SESSION 2\n"
	          "P 0 0 1\n"
	          "T E 2f746d702f612e747874\n"
	          "P 1 0 1\n"
	          "T F 2f746d70 utf8\n"
	          "P 2 0 1\n"
	          "T C 2f746d70 utf8\n");
	session::State state;
	std::string error;
	CHECK_FALSE(session::Load(state, missing, error));

	const auto extra = temp.path() / "extra.txt";
	WriteFile(extra,
	          "PREFIX_EXPLORER_SESSION 2\n"
	          "P 0 0 1\n"
	          "T E 2f746d702f612e747874 utf8 extra\n"
	          "P 1 0 1\n"
	          "T F 2f746d70 utf8\n"
	          "P 2 0 1\n"
	          "T C 2f746d70 utf8\n");
	CHECK_FALSE(session::Load(state, extra, error));
}

TEST_CASE("session: 存在しないパスもタブ種別を保って復元できる")
{
	TempDir temp;
	const auto missing = temp.path() / "missing.txt";

	auto filer = Tab::CreateRestoredTab(Tab::Kind::Filer, missing);
	CHECK(filer.Type() == Tab::Kind::Filer);
	CHECK(filer.Path() == std::filesystem::absolute(missing).lexically_normal());
	CHECK_FALSE(filer.FilerContent().Model().error().empty());

	auto editor = Tab::CreateRestoredTab(Tab::Kind::TextEditor, missing);
	CHECK(editor.Type() == Tab::Kind::TextEditor);
	CHECK(editor.Path() == missing);
	CHECK_FALSE(editor.EditorContent().IsLoaded());

	auto prompt = Tab::CreateRestoredTab(Tab::Kind::CommandPrompt, missing.parent_path() / "gone");
	CHECK(prompt.Type() == Tab::Kind::CommandPrompt);
	CHECK(prompt.Path() == std::filesystem::absolute(missing.parent_path() / "gone").lexically_normal());
}

TEST_CASE("filer tab: 移動後のディレクトリ名をタブに表示する")
{
	TempDir temp;
	const auto child = temp.path() / "child";
	std::filesystem::create_directory(child);

	auto tab = Tab::CreateRestoredTab(Tab::Kind::Filer, temp.path());
	CHECK(tab.Label(0) == std::string("\uf07b ") + Tab::TitleFromPath(temp.path()));

	REQUIRE(tab.FilerContent().Model().open(child));
	CHECK(tab.Label(0) == std::string("\uf07b ") + Tab::TitleFromPath(child));
}
