#include <doctest/doctest.h>

#include <array>
#include <filesystem>

#include "SDL3-wrapper/SDL3.h"
#include "app_layout.h"
#include "file_drop_controller.h"
#include "panel.h"
#include "test_support.h"

using namespace test_support;

namespace
{
AppLayout MakeLayout()
{
	AppLayout layout;
	layout.viewport = {0, 0, 800, 600};
	layout.bottomPanelY = 360;
	return layout;
}
} // namespace

TEST_CASE("FileDropController: resolves tab bar and panel content targets")
{
	TempDir temp;
	const auto dir = temp.path() / "dir";
	std::filesystem::create_directory(dir);

	std::array<Panel, PanelCount> panels{Panel{}, Panel{}, Panel{Tab::CreateCommandPromptTab()}};
	panels[ToIndex(PanelId::Left)].Current().FilerContent().Model().open(dir);
	panels[ToIndex(PanelId::Right)].OpenTextFileInNewTab(temp.path() / "a.txt", TextEncoding::Utf8());

	const auto layout = MakeLayout();
	const auto left = layout.PanelArea(PanelId::Left);
	const auto bar = layout.TabBarArea(left);
	const auto content = layout.ContentArea(left);

	const auto barTarget =
		FileDropController::ResolveDropTarget({bar.rect.x + 5, bar.rect.y + 2}, layout, panels, nullptr);
	CHECK(barTarget.kind == FileDropController::DropKind::TabBar);
	CHECK(barTarget.panel == PanelId::Left);

	const auto contentTarget =
		FileDropController::ResolveDropTarget({content.rect.x + 5, content.rect.y + 5}, layout, panels, nullptr);
	CHECK(contentTarget.kind == FileDropController::DropKind::Filer);
	CHECK(contentTarget.panel == PanelId::Left);
	CHECK(contentTarget.directory == dir);

	const auto promptContent = layout.ContentArea(layout.PanelArea(PanelId::Bottom));
	const auto promptTarget = FileDropController::ResolveDropTarget(
		{promptContent.rect.x + 5, promptContent.rect.y + 5}, layout, panels, nullptr);
	CHECK(promptTarget.kind == FileDropController::DropKind::CommandPrompt);
	CHECK(promptTarget.panel == PanelId::Bottom);

	const auto rightContent = layout.ContentArea(layout.PanelArea(PanelId::Right));
	const auto editorTarget = FileDropController::ResolveDropTarget(
		{rightContent.rect.x + 5, rightContent.rect.y + 5}, layout, panels, nullptr);
	CHECK(editorTarget.kind == FileDropController::DropKind::OpenInTab);
	CHECK(editorTarget.panel == PanelId::Right);
}

TEST_CASE("FileDropController: finish returns focus-only action for same filer source")
{
	TempDir temp;
	const auto dir = temp.path() / "dir";
	std::filesystem::create_directory(dir);
	const auto file = dir / "a.txt";
	WriteFile(file, "x");

	std::array<Panel, PanelCount> panels{Panel{}, Panel{}, Panel{Tab::CreateCommandPromptTab()}};
	panels[ToIndex(PanelId::Left)].Current().FilerContent().Model().open(dir);

	const auto layout = MakeLayout();
	const auto content = layout.ContentArea(layout.PanelArea(PanelId::Left));
	const SDL3::Point point{content.rect.x + 10, content.rect.y + 10};

	FileDropController drag;
	drag.Arm(point, PanelId::Left, panels[ToIndex(PanelId::Left)].FocusedIndex(), dir, {file});
	CHECK(drag.Update({point.point.x + 10, point.point.y + 10}, layout, panels, nullptr, 4));

	const auto action = drag.Finish({point.point.x + 10, point.point.y + 10}, layout, panels, nullptr, SDL_KMOD_NONE);
	CHECK(action.focus);
	CHECK(action.type == FileDropController::DropAction::Type::None);
	CHECK(action.panel == PanelId::Left);
}

TEST_CASE("FileDropController: finish chooses transfer mode from modifiers")
{
	TempDir temp;
	const auto src = temp.path() / "src";
	const auto dst = temp.path() / "dst";
	std::filesystem::create_directory(src);
	std::filesystem::create_directory(dst);
	const auto file = src / "a.txt";
	WriteFile(file, "x");

	std::array<Panel, PanelCount> panels{Panel{}, Panel{}, Panel{Tab::CreateCommandPromptTab()}};
	panels[ToIndex(PanelId::Left)].Current().FilerContent().Model().open(src);
	panels[ToIndex(PanelId::Right)].Current().FilerContent().Model().open(dst);

	const auto layout = MakeLayout();
	const auto dstContent = layout.ContentArea(layout.PanelArea(PanelId::Right));
	const SDL3::Point target{dstContent.rect.x + 10, dstContent.rect.y + 10};

	FileDropController drag;
	drag.Arm({0, 0}, PanelId::Left, 0, src, {file});
	REQUIRE(drag.Update({10, 10}, layout, panels, nullptr, 4));
	auto action = drag.Finish(target, layout, panels, nullptr, SDL_KMOD_NONE);
	CHECK(action.type == FileDropController::DropAction::Type::Transfer);
	CHECK(action.panel == PanelId::Right);
	CHECK(action.directory == dst);
	const bool sameVolume = !src.root_name().empty() && src.root_name() == dst.root_name();
	CHECK(action.mode == (sameVolume ? file_ops::Mode::Move : file_ops::Mode::Copy));

	drag.Arm({0, 0}, PanelId::Left, 0, src, {file});
	REQUIRE(drag.Update({10, 10}, layout, panels, nullptr, 4));
	action = drag.Finish(target, layout, panels, nullptr, SDL_KMOD_CTRL);
	CHECK(action.mode == file_ops::Mode::Copy);

	drag.Arm({0, 0}, PanelId::Left, 0, src, {file});
	REQUIRE(drag.Update({10, 10}, layout, panels, nullptr, 4));
	action = drag.Finish(target, layout, panels, nullptr, SDL_KMOD_SHIFT);
	CHECK(action.mode == file_ops::Mode::Move);
}

TEST_CASE("FileDropController: dropping into command prompt inserts paths")
{
	TempDir temp;
	const auto file = temp.path() / "a.txt";
	WriteFile(file, "x");
	std::array<Panel, PanelCount> panels{Panel{}, Panel{}, Panel{Tab::CreateCommandPromptTab()}};
	const auto layout = MakeLayout();
	const auto promptContent = layout.ContentArea(layout.PanelArea(PanelId::Bottom));
	const SDL3::Point target{promptContent.rect.x + 10, promptContent.rect.y + 10};

	FileDropController drag;
	drag.Arm({0, 0}, PanelId::Left, 0, temp.path(), {file});
	REQUIRE(drag.Update({10, 10}, layout, panels, nullptr, 4));
	const auto action = drag.Finish(target, layout, panels, nullptr, SDL_KMOD_NONE);
	CHECK(action.type == FileDropController::DropAction::Type::InsertPromptPaths);
	CHECK(action.panel == PanelId::Bottom);
	REQUIRE(action.paths.size() == 1);
	CHECK(action.paths[0] == file);
}
