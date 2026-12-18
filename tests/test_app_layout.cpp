#include <doctest/doctest.h>

#include <limits>
#include <string>

#include "SDL3-wrapper/SDL3.h"

#include "app_layout.h"
#include "panel.h"

namespace
{
// 最大化して PanelArea(id) を viewport そのものにし、座標を読みやすくする。
AppLayout MakeLayout(int width, int height)
{
	AppLayout layout;
	layout.viewport = {0, 0, width, height};
	layout.maximized = PanelId::Left;
	return layout;
}

Panel MakeTabs(ui::Count count)
{
	Panel panel;
	panel.Tabs().clear();
	for (ui::Index i = 0; i < count; ++i) panel.Tabs().emplace_back(std::string(1, static_cast<char>('A' + i)));
	return panel;
}

SDL_Event WheelEvent(float x, float y, int integerX = 0, int integerY = 0,
					 SDL_MouseWheelDirection direction = SDL_MOUSEWHEEL_NORMAL)
{
	SDL_Event event{};
	event.type = SDL_EVENT_MOUSE_WHEEL;
	event.wheel.x = x;
	event.wheel.y = y;
	event.wheel.integer_x = integerX;
	event.wheel.integer_y = integerY;
	event.wheel.direction = direction;
	return event;
}
} // namespace

TEST_CASE("AppLayout: タブが多いとスクロール範囲が生じる")
{
	const auto layout = MakeLayout(200, 32);
	const auto area = layout.viewport;
	const auto panel = MakeTabs(10);

	const int tabWidth = layout.TabWidth(panel, 0);
	const int pitch = tabWidth + AppLayout::tabBarInset;
	const int stripWidth = AppLayout::tabBarInset + 10 * pitch;
	CHECK(stripWidth > area.rect.w);
	CHECK(layout.TabStripWidth(panel) == stripWidth);
	CHECK(layout.MaxTabScroll(panel, area) == stripWidth - area.rect.w);
	CHECK(layout.ClampTabScroll(panel, area, -5) == 0);
	CHECK(layout.ClampTabScroll(panel, area, stripWidth) == stripWidth - area.rect.w);

	// 幅が足りなければスクロール不要。
	const auto wide = MakeLayout(stripWidth + 10, 32);
	CHECK(wide.MaxTabScroll(panel, wide.viewport) == 0);
}

TEST_CASE("AppLayout: スクロールした矩形はバーの中だけが当たり判定を持つ")
{
	const auto layout = MakeLayout(200, 32);
	const auto area = layout.viewport;
	auto panel = MakeTabs(10);

	const int tabWidth = layout.TabWidth(panel, 0);
	const int maxScroll = layout.MaxTabScroll(panel, area);

	panel.SetTabScroll(0);
	const auto first = layout.TabRects(panel, area);
	REQUIRE(first.size() == 10);
	CHECK(first.front().rect.x == AppLayout::tabBarInset);
	CHECK(first.back().rect.x + first.back().rect.w == layout.TabStripWidth(panel) - AppLayout::tabBarInset);

	const auto hit0 = layout.TabIndexAt(panel, PanelId::Left, {AppLayout::tabBarInset + 1, 10});
	CHECK(hit0.onBar);
	REQUIRE(hit0.tab.has_value());
	CHECK(*hit0.tab == 0);
	CHECK_FALSE(hit0.scrollLeft);
	CHECK_FALSE(hit0.scrollRight);

	// 最後までスクロールすると最後のタブが右端に収まり、左端に矢印が出る。
	panel.SetTabScroll(maxScroll);
	const auto last = layout.TabRects(panel, area);
	CHECK(last.front().rect.x == AppLayout::tabBarInset - maxScroll);
	CHECK(last.back().rect.x + last.back().rect.w == area.rect.w - AppLayout::tabBarInset);

	const int lastCenter = last.back().rect.x + tabWidth / 2;
	CHECK(lastCenter >= AppLayout::tabScrollArrowHitWidth);
	const auto rightTab = layout.TabIndexAt(panel, PanelId::Left, {lastCenter, 10});
	CHECK(rightTab.onBar);
	REQUIRE(rightTab.tab.has_value());
	CHECK(*rightTab.tab == 9);

	const auto arrow = layout.TabIndexAt(panel, PanelId::Left, {5, 10});
	CHECK(arrow.onBar);
	CHECK_FALSE(arrow.tab.has_value());
	CHECK(arrow.scrollLeft);
	CHECK_FALSE(arrow.scrollRight);

	// バー外やタブ間の隙間はタブではない。
	CHECK_FALSE(layout.TabIndexAt(panel, PanelId::Left, {area.rect.w + 1, 10}).onBar);
	panel.SetTabScroll(0);
	const auto gap = layout.TabIndexAt(panel, PanelId::Left,
									   {AppLayout::tabBarInset + tabWidth + 1, 10});
	CHECK(gap.onBar);
	CHECK_FALSE(gap.tab.has_value());
}

TEST_CASE("AppLayout: スクロール矢印は必要な方向にだけ出る")
{
	const auto layout = MakeLayout(200, 32);
	const auto area = layout.viewport;
	auto panel = MakeTabs(10);
	const int maxScroll = layout.MaxTabScroll(panel, area);

	CHECK_FALSE(layout.TabScrollArrowArea(panel, area, false).has_value());
	REQUIRE(layout.TabScrollArrowArea(panel, area, true).has_value());
	CHECK(layout.TabScrollArrowArea(panel, area, true)->rect.x == 200 - AppLayout::tabScrollArrowHitWidth);

	panel.SetTabScroll(50);
	REQUIRE(layout.TabScrollArrowArea(panel, area, false).has_value());
	CHECK(layout.TabScrollArrowArea(panel, area, false)->rect.x == 0);
	CHECK(layout.TabScrollArrowArea(panel, area, false)->rect.w == AppLayout::tabScrollArrowHitWidth);

	panel.SetTabScroll(maxScroll);
	CHECK(layout.TabScrollArrowArea(panel, area, false).has_value());
	CHECK_FALSE(layout.TabScrollArrowArea(panel, area, true).has_value());

	// 極端に狭いバーでは矢印がバーを覆い尽くさないようにする。
	const auto narrow = MakeLayout(30, 32);
	panel.SetTabScroll(50);
	CHECK_FALSE(narrow.TabScrollArrowArea(panel, narrow.viewport, false).has_value());
	CHECK_FALSE(narrow.TabScrollArrowArea(panel, narrow.viewport, true).has_value());
}

TEST_CASE("AppLayout: アクティブタブを表示するスクロールは必要最小限")
{
	const auto layout = MakeLayout(200, 32);
	const auto area = layout.viewport;
	const auto panel = MakeTabs(10);
	const int maxScroll = layout.MaxTabScroll(panel, area);

	CHECK(layout.ScrollToRevealTab(panel, area, 0, maxScroll) == 0);
	CHECK(layout.ScrollToRevealTab(panel, area, 0, 0) == 0);
	CHECK(layout.ScrollToRevealTab(panel, area, 9, 0) == maxScroll);
	CHECK(layout.ScrollToRevealTab(panel, area, 9, maxScroll) == maxScroll);
}

TEST_CASE("AppLayout: ドラッグの挿入位置とキャレットもスクロールに追従する")
{
	const auto layout = MakeLayout(200, 32);
	const auto area = layout.viewport;
	auto panel = MakeTabs(10);
	const int tabWidth = layout.TabWidth(panel, 0);
	const int pitch = tabWidth + AppLayout::tabBarInset;
	const int scroll = pitch * 2;
	panel.SetTabScroll(scroll);
	REQUIRE(layout.ClampTabScroll(panel, area, scroll) == scroll);

	// バーの左端付近はストリップのタブ 2 の前半に当たる。
	CHECK(layout.TabInsertIndex(panel, PanelId::Left, {AppLayout::tabBarInset + 1, 10}) == 2);
	const int caret = layout.TabInsertX(panel, PanelId::Left, 2);
	CHECK(caret >= area.rect.x + AppLayout::tabBarInset);
	CHECK(caret <= area.rect.x + area.rect.w - AppLayout::tabBarInset);

	// バーより狭い幅でも clamp の上下限が反転しない。
	const auto narrow = MakeLayout(2, 32);
	const int narrowCaret = narrow.TabInsertX(panel, PanelId::Left, 9);
	CHECK(narrowCaret == AppLayout::tabBarInset);
}

TEST_CASE("AppLayout: ホイール方向は右のタブを表示する向きへ変換される")
{
	constexpr int step = 50;
	CHECK(AppLayout::TabWheelPixels(WheelEvent(1.0f, 0.0f), step) == step);
	CHECK(AppLayout::TabWheelPixels(WheelEvent(-1.0f, 0.0f), step) == -step);
	// 縦ホイールは下方向（integer_y < 0）を右スクロールとして扱う。
	CHECK(AppLayout::TabWheelPixels(WheelEvent(0.0f, -1.0f, 0, -1), step) == step);
	CHECK(AppLayout::TabWheelPixels(WheelEvent(0.0f, 1.0f, 0, 1), step) == -step);
	CHECK(AppLayout::TabWheelPixels(WheelEvent(1.0f, 0.0f, 1, 0, SDL_MOUSEWHEEL_FLIPPED), step) == -step);
	// 右スティックの細かい倾斜は小数のままピクセルへ変換する。
	CHECK(AppLayout::TabWheelPixels(WheelEvent(0.5f, 0.0f), step) == step / 2);
}

TEST_CASE("Panel: タブスクロールは負方向とオーバーフローに安全")
{
	Panel panel;
	CHECK(panel.TabScroll() == 0);
	panel.SetTabScroll(-10);
	CHECK(panel.TabScroll() == 0);

	panel.ScrollTabs(50);
	CHECK(panel.TabScroll() == 50);
	panel.ScrollTabs(-20);
	CHECK(panel.TabScroll() == 30);
	panel.ScrollTabs(-1000);
	CHECK(panel.TabScroll() == 0);
	panel.ScrollTabs(std::numeric_limits<int>::max());
	CHECK(panel.TabScroll() == std::numeric_limits<int>::max());
}
