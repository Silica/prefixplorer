#include <doctest/doctest.h>

#include <array>
#include <filesystem>

#include "session_controller.h"
#include "test_support.h"

using namespace test_support;

namespace
{
std::array<Panel, PanelCount> MakePanels(const std::filesystem::path &dir)
{
	// 保存時の文字コードを復元時に読み直せるよう、実ファイルを用意する。
	WriteFile(dir / "a.txt", "hello\n");
	std::array<Panel, PanelCount> panels{Panel{}, Panel{}, Panel{Tab::CreateCommandPromptTab()}};
	panels[0].Current().FilerContent().Model().open(dir);
	panels[1] = Panel{Tab::CreateEditorTab(dir / "a.txt", TextEncoding{932})};
	panels[2] = Panel{Tab::CreateCommandPromptTab(dir)};
	return panels;
}
} // namespace

TEST_CASE("SessionController: capture/apply round trip keeps tab kinds and encoding")
{
	TempDir temp;
	auto panels = MakePanels(temp.path());
	panels[0].OpenCommandPromptTab(temp.path());

	const auto state = SessionController::Capture(panels);
	REQUIRE(state[0].tabs.size() == 2);
	CHECK(state[0].tabs[0].kind == session::TabKind::Filer);
	CHECK(state[1].tabs[0].kind == session::TabKind::Editor);
	CHECK(state[1].tabs[0].encoding.codePage == 932);
	CHECK(state[2].tabs[0].kind == session::TabKind::CommandPrompt);

	std::array<Panel, PanelCount> restored{Panel{}, Panel{}, Panel{Tab::CreateCommandPromptTab()}};
	SessionController::Apply(state, restored);
	REQUIRE(restored[0].Tabs().size() == 2);
	CHECK(restored[0].Tabs()[0].IsFiler());
	// アクティブタブは保存時の CommandPrompt のまま復元される。
	CHECK(restored[0].Current().IsCommandPrompt());
	CHECK(restored[1].Current().IsTextEditor());
	CHECK(restored[1].Current().EditorContent().Encoding().codePage == 932);
	CHECK(restored[2].Current().IsCommandPrompt());
	CHECK(restored[2].Current().Path() == temp.path());
}

TEST_CASE("SessionController: save skips unchanged state and falls back on failure")
{
	TempDir temp;
	auto panels = MakePanels(temp.path());
	const auto fallback = temp.path() / "fallback-session.txt";
	const auto blockedDir = temp.path() / "blocked";
	std::filesystem::create_directory(blockedDir);

	SessionController controller;
	controller.SetFallbackPath(fallback);
	config::Settings settings;
	settings.sessionFile = ToUtf8(blockedDir); // directory path: save should fail and trigger fallback
	controller.ResolvePath(settings, temp.path() / "settings.txt");

	const auto first = controller.Save(panels, false);
	CHECK(first.saved);
	CHECK(first.usedFallback);
	CHECK_FALSE(first.error.empty());
	CHECK(first.saveError.empty());
	CHECK(controller.Path() == fallback);
	CHECK(std::filesystem::exists(fallback));

	const auto second = controller.Save(panels, true);
	CHECK_FALSE(second.saved);
	CHECK(second.skipped);

	panels[0].OpenCommandPromptTab(temp.path());
	const auto third = controller.Save(panels, true);
	CHECK(third.saved);
	CHECK_FALSE(third.skipped);
}

TEST_CASE("SessionController: load reports missing and invalid files without applying")
{
	TempDir temp;
	SessionController controller;
	controller.SetFallbackPath(temp.path() / "fallback.txt");

	config::Settings settings;
	settings.sessionFile = "missing.txt";
	controller.ResolvePath(settings, temp.path() / "settings.txt");

	const auto missing = controller.Load();
	CHECK(missing.status == SessionController::LoadResult::Status::Missing);

	const auto invalidPath = temp.path() / "invalid.txt";
	WriteFile(invalidPath, "not a session\n");
	settings.sessionFile = ToUtf8(invalidPath.filename());
	controller.ResolvePath(settings, temp.path() / "settings.txt");
	const auto invalid = controller.Load();
	CHECK(invalid.status == SessionController::LoadResult::Status::Error);
	CHECK_FALSE(invalid.error.empty());
}
