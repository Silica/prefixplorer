#include <doctest/doctest.h>

#include <array>
#include <filesystem>
#include <string>

#include "SDL3-wrapper/SDL3.h"
#include "app_layout.h"
#include "panel.h"
#include "tab_drag_controller.h"

namespace
{
AppLayout MakeLayout(int width, int height)
{
	AppLayout layout;
	layout.viewport = {0, 0, width, height};
	layout.maximized = PanelId::Left; // PanelArea(Left) == viewport
	return layout;
}

Panel MakeTabs(ui::Count count)
{
	Panel panel;
	panel.Tabs().clear();
	for (ui::Index i = 0; i < count; ++i)
	{
		// 既定の Filer タブはカレントディレクトリ名がラベルになるため、
		// テスト結果が実行環境のパス長に左右されないよう短い名前のエディタタブを使う。
		const auto name = std::string(1, static_cast<char>('A' + i));
		Tab tab;
		tab.OpenFileInEditor(std::filesystem::path("__tab_drag_test__") / name, TextEncoding::Utf8());
		panel.Tabs().push_back(std::move(tab));
	}
	return panel;
}
} // namespace

TEST_CASE("TabDragController: begin/update/finish reorders within same panel")
{
	std::array<Panel, PanelCount> panels{MakeTabs(3), MakeTabs(1), MakeTabs(1)};
	const auto layout = MakeLayout(400, 40);
	const auto rects = layout.TabRects(panels[ToIndex(PanelId::Left)], layout.PanelArea(PanelId::Left));
	REQUIRE(rects.size() == 3);

	TabDragController drag;
	REQUIRE(drag.Begin(panels, PanelId::Left, {rects[0].rect.x + 2, rects[0].rect.y + 2}, layout, {}));
	CHECK(drag.IsArmed());
	CHECK_FALSE(drag.IsActive());

	// small move: still armed
	CHECK_FALSE(drag.Update(panels, {rects[0].rect.x + 3, rects[0].rect.y + 2}, layout, 4));
	CHECK(drag.IsArmed());

	// move over tab 2 area -> active
	const auto target = SDL3::Point{rects[2].rect.x + rects[2].rect.w - 2, rects[2].rect.y + 2};
	CHECK(drag.Update(panels, target, layout, 4));
	CHECK(drag.IsActive());

	const auto result = drag.Finish(panels, target, layout, {});
	CHECK(result.consumed);
	CHECK(result.changed);
	CHECK_FALSE(result.focusChanged);
	REQUIRE(panels[0].Tabs().size() == 3);
	CHECK(panels[0].FocusedIndex() == 2);
	CHECK(panels[0].Tabs()[2].Title() == "A");
}

TEST_CASE("TabDragController: same-panel reorder keeps tab geometry when source is skipped")
{
	std::array<Panel, PanelCount> panels{MakeTabs(3), MakeTabs(1), MakeTabs(1)};
	const auto layout = MakeLayout(400, 40);
	const auto rects = layout.TabRects(panels[ToIndex(PanelId::Left)], layout.PanelArea(PanelId::Left));
	REQUIRE(rects.size() == 3);

	TabDragController drag;
	REQUIRE(drag.Begin(panels, PanelId::Left, {rects[0].rect.x + 2, rects[0].rect.y + 2}, layout, {}));
	const auto target = SDL3::Point{rects[1].rect.x + rects[1].rect.w - 2, rects[1].rect.y + 2};
	CHECK(drag.Update(panels, target, layout, 4));

	const auto result = drag.Finish(panels, target, layout, {});
	CHECK(result.changed);
	REQUIRE(panels[0].Tabs().size() == 3);
	CHECK(panels[0].Tabs()[0].Title() == "B");
	CHECK(panels[0].Tabs()[1].Title() == "A");
	CHECK(panels[0].Tabs()[2].Title() == "C");
	CHECK(panels[0].FocusedIndex() == 1);
}

TEST_CASE("TabDragController: armed release is consumed but does not reorder")
{
	std::array<Panel, PanelCount> panels{MakeTabs(2), MakeTabs(1), MakeTabs(1)};
	const auto layout = MakeLayout(400, 40);
	const auto rects = layout.TabRects(panels[0], layout.PanelArea(PanelId::Left));
	REQUIRE(rects.size() == 2);

	TabDragController drag;
	REQUIRE(drag.Begin(panels, PanelId::Left, {rects[0].rect.x + 1, rects[0].rect.y + 1}, layout, {}));
	const auto result = drag.Finish(panels, {rects[0].rect.x + 1, rects[0].rect.y + 1}, layout, {});
	CHECK(result.consumed);
	CHECK_FALSE(result.changed);
	CHECK(panels[0].Tabs()[0].Title() == "A");
}

TEST_CASE("TabDragController: cross-panel move inserts and uses fallback when source empties")
{
	std::array<Panel, PanelCount> panels{MakeTabs(1), MakeTabs(1), MakeTabs(1)};
	const auto layout = MakeLayout(400, 40);
	const auto rects = layout.TabRects(panels[0], layout.PanelArea(PanelId::Left));
	REQUIRE(rects.size() == 1);

	TabDragController drag;
	REQUIRE(drag.Begin(panels, PanelId::Left, {rects[0].rect.x + 1, rects[0].rect.y + 1}, layout, {}));

	// Drag to bottom panel content area.
	auto bottomLayout = layout;
	bottomLayout.maximized.reset();
	bottomLayout.bottomPanelY = 300;
	// compute viewport-sized layout for cross panel
	AppLayout full;
	full.viewport = {0, 0, 800, 600};
	full.bottomPanelY = 300;
	const auto bottomArea = full.PanelArea(PanelId::Bottom);
	const auto content = full.ContentArea(bottomArea);
	const SDL3::Point target{content.rect.x + 10, content.rect.y + 10};
	REQUIRE(drag.Update(panels, target, full, 1));

	bool fallbackCalled = false;
	const auto result = drag.Finish(panels, target, full, [&](PanelId id, const Tab &) {
		fallbackCalled = true;
		CHECK(id == PanelId::Left);
		return Tab{"fallback"};
	});

	CHECK(result.consumed);
	CHECK(result.changed);
	CHECK(result.focusChanged);
	CHECK(result.focusPanel == PanelId::Bottom);
	CHECK(fallbackCalled);
	REQUIRE(panels[ToIndex(PanelId::Left)].Tabs().size() == 1);
	CHECK(panels[ToIndex(PanelId::Left)].Tabs()[0].Title() == "fallback");
	REQUIRE(panels[ToIndex(PanelId::Bottom)].Tabs().size() == 2);
	CHECK(panels[ToIndex(PanelId::Bottom)].Tabs().back().Title() == "A");
}

TEST_CASE("TabDragController: drop outside panels does not change tabs")
{
	std::array<Panel, PanelCount> panels{MakeTabs(2), MakeTabs(1), MakeTabs(1)};
	AppLayout full;
	full.viewport = {0, 0, 800, 600};
	full.bottomPanelY = 300;
	const auto rects = full.TabRects(panels[0], full.PanelArea(PanelId::Left));
	REQUIRE(rects.size() == 2);

	TabDragController drag;
	REQUIRE(drag.Begin(panels, PanelId::Left, {rects[0].rect.x + 1, rects[0].rect.y + 1}, full, {}));
	CHECK(drag.Update(panels, {5000, 5000}, full, 1));
	const auto result = drag.Finish(panels, {5000, 5000}, full, {});
	CHECK(result.consumed);
	CHECK_FALSE(result.changed);
	CHECK(panels[0].Tabs()[0].Title() == "A");
	CHECK(panels[0].Tabs()[1].Title() == "B");
}
