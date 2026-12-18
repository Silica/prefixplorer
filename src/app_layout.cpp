#include "app_layout.h"

#include <algorithm>

#include "settings.h"
#include "text_renderer.h"
#include "utf8.h"

int AppLayout::DividerY() const
{
	const int height = viewport.rect.h;
	const int min = config::Current().minPanelHeight;
	const int upper = std::max(0, height - min);
	if (upper < min) return height / 2;
	return std::clamp(bottomPanelY, min, upper);
}

SDL3::Rect AppLayout::TopArea(PanelId id) const
{
	const int width = viewport.rect.w;
	const int bottom = DividerY();
	const int left = width / 2;
	if (id == PanelId::Left) return {0, 0, left, bottom};
	return {left, 0, width - left, bottom};
}

SDL3::Rect AppLayout::BottomArea() const
{
	const int width = viewport.rect.w;
	const int height = viewport.rect.h;
	const int bottom = DividerY();
	return {0, bottom, width, height - bottom};
}

SDL3::Rect AppLayout::PanelArea(PanelId id) const
{
	if (maximized) return *maximized == id ? viewport : SDL3::Rect{0, 0, 0, 0};
	return id == PanelId::Bottom ? BottomArea() : TopArea(id);
}

SDL3::Rect AppLayout::DividerHandle() const
{
	if (maximized) return {0, 0, 0, 0};
	const int y = DividerY();
	const int top = std::max(viewport.rect.y, y - (dividerHitHeight - 1));
	return {viewport.rect.x, top, viewport.rect.w, dividerHitHeight};
}

int AppLayout::TabBarHeight() const
{
	const auto &cfg = config::Current();
	const int line = font && *font ? font->GetLineSkip() : cfg.fallbackLineHeight;
	return std::max(cfg.tabBarMinHeight, line + cfg.tabBarPadding);
}

SDL3::Rect AppLayout::TabBarArea(const SDL3::Rect &area) const
{ return {area.rect.x, area.rect.y, area.rect.w, std::min(TabBarHeight(), area.rect.h)}; }

SDL3::Rect AppLayout::ContentArea(const SDL3::Rect &area) const
{
	const int bar = TabBarArea(area).rect.h;
	return {area.rect.x, area.rect.y + bar, area.rect.w, std::max(0, area.rect.h - bar)};
}

std::string AppLayout::TabDisplayLabel(const Tab &tab, ui::Index index)
{
	auto label = TabLabel(tab, index);
	if (utf8::CharacterCount(label) > maxTabLabelChars)
	{
		std::size_t end = 0;
		for (ui::Count count = 0; count < tabLabelKeepChars && end < label.size(); ++count)
			end = utf8::NextBoundary(label, end);
		label = label.substr(0, end) + "...";
	}
	return label;
}

int AppLayout::TabWidth(const Panel &p, ui::Index index) const
{
	if (index >= p.Tabs().size()) return tabMinWidth;
	return std::max(tabMinWidth, TextWidth(font, TabDisplayLabel(p.Tabs()[index], index)) + tabLabelPadding);
}

int AppLayout::TabStripWidth(const Panel &p) const
{
	int w = tabBarInset;
	for (ui::Index i = 0; i < p.Tabs().size(); ++i) w += TabWidth(p, i) + tabBarInset;
	return w;
}

int AppLayout::MaxTabScroll(const Panel &p, const SDL3::Rect &area) const
{
	const auto bar = TabBarArea(area);
	// strip は両端の inset を含む幅。最後のタブの右端が bar の右端から
	// inset だけ内側に来る位置までがスクロール範囲。
	return std::max(0, TabStripWidth(p) - bar.rect.w);
}

int AppLayout::ClampTabScroll(const Panel &p, const SDL3::Rect &area, int scroll) const
{ return std::clamp(scroll, 0, MaxTabScroll(p, area)); }

int AppLayout::ScrollToRevealTab(const Panel &p, const SDL3::Rect &area, ui::Index index, int scroll) const
{
	const auto bar = TabBarArea(area);
	const int leftBound = tabBarInset;
	const int rightBound = std::max(leftBound, bar.rect.w - tabBarInset);
	scroll = ClampTabScroll(p, area, scroll);

	int x = tabBarInset;
	for (ui::Index i = 0; i < p.Tabs().size(); ++i)
	{
		const int tabW = TabWidth(p, i);
		if (i == index)
		{
			const int left = x - scroll;
			const int right = left + tabW;
			// タブ自体がバーより広い場合は左端を合わせる（ラベル頭を必ず見せる）。
			if (left < leftBound) scroll -= leftBound - left;
			else if (right > rightBound) scroll += right - rightBound;
			return ClampTabScroll(p, area, scroll);
		}
		x += tabW + tabBarInset;
	}
	return ClampTabScroll(p, area, scroll);
}

std::optional<SDL3::Rect> AppLayout::TabScrollArrowArea(const Panel &p, const SDL3::Rect &area, bool right) const
{
	const auto bar = TabBarArea(area);
	if (bar.rect.w <= tabScrollArrowHitWidth * 2) return std::nullopt;
	const int scroll = ClampTabScroll(p, area, p.TabScroll());
	if (right ? scroll >= MaxTabScroll(p, area) : scroll <= 0) return std::nullopt;
	const int x = right ? bar.rect.x + bar.rect.w - tabScrollArrowHitWidth : bar.rect.x;
	return SDL3::Rect{x, bar.rect.y, tabScrollArrowHitWidth, bar.rect.h};
}

ScrollBar::Layout AppLayout::TabScrollLayout(const Panel &p, const SDL3::Rect &area) const
{
	ScrollBar::Layout layout;
	const auto bar = TabBarArea(area);
	const int total = TabStripWidth(p);
	const int visible = bar.rect.w;
	const int maxScroll = MaxTabScroll(p, area);
	if (bar.rect.w <= 0 || bar.rect.h <= 0 || maxScroll <= 0 || total <= visible) return layout;
	layout.visible = true;
	layout.maxScroll = ui::ToCount(maxScroll);
	// タブの当たり判定を邪魔しないよう、バー下端の細い領域だけを使う。
	const int thickness = 3;
	const int inset = tabScrollArrowHitWidth;
	const int w = std::max(0, bar.rect.w - inset * 2);
	layout.track = {bar.rect.x + inset, bar.rect.y + bar.rect.h - thickness - 1, w, thickness};
	if (layout.track.rect.w <= 0)
	{
		layout.visible = false;
		return layout;
	}
	const int thumbW = std::clamp(static_cast<int>(static_cast<int64_t>(w) * visible / total), 10, w);
	const int range = std::max(0, w - thumbW);
	const int left =
		range == 0 ? 0
				   : static_cast<int>(static_cast<int64_t>(range) * ClampTabScroll(p, area, p.TabScroll()) / maxScroll);
	layout.thumb = {layout.track.rect.x + left, layout.track.rect.y, thumbW, thickness};
	return layout;
}

int AppLayout::TabWheelPixels(const SDL_Event &event, int stepPx)
{
	// 横ホイール / 右スティック X は右へ倒すと右のタブへ。
	// 縦ホイールをタブバーに読み替えるときは、下へ回すと右のタブへ。
	const float flip = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1.0f : 1.0f;
	float value = 0.0f;
	if (event.wheel.integer_x != 0 || event.wheel.x != 0.0f)
		value = event.wheel.integer_x != 0 ? static_cast<float>(event.wheel.integer_x) : event.wheel.x;
	else if (event.wheel.integer_y != 0 || event.wheel.y != 0.0f)
		value = event.wheel.integer_y != 0 ? static_cast<float>(-event.wheel.integer_y) : -event.wheel.y;
	return static_cast<int>(flip * value * static_cast<float>(stepPx));
}

std::vector<SDL3::Rect> AppLayout::TabRects(const Panel &p, const SDL3::Rect &area) const
{
	const auto bar = TabBarArea(area);
	std::vector<SDL3::Rect> rects;
	const int scroll = ClampTabScroll(p, area, p.TabScroll());
	int x = bar.rect.x + tabBarInset - scroll;
	const int y = bar.rect.y + tabBarInset;
	const int h = std::max(0, bar.rect.h - tabBarInset * 2);
	for (ui::Index i = 0; i < p.Tabs().size(); ++i)
	{
		rects.push_back({x, y, TabWidth(p, i), h});
		x += rects.back().rect.w + tabBarInset;
	}
	return rects;
}

AppLayout::TabBarHit AppLayout::TabIndexAt(const Panel &p, PanelId id, const SDL3::Point &point) const
{
	const auto area = PanelArea(id);
	const auto bar = TabBarArea(area);
	if (!bar.PointInRect(point)) return {};

	// スクロール矢印/バーはタブの上に重なるので、タブより先に判定する。
	if (const auto left = TabScrollArrowArea(p, area, false); left && left->PointInRect(point))
		return {true, std::nullopt, true, false, false};
	if (const auto right = TabScrollArrowArea(p, area, true); right && right->PointInRect(point))
		return {true, std::nullopt, false, true, false};
	const auto scrollBar = TabScrollLayout(p, area);
	if (scrollBar.visible && scrollBar.track.PointInRect(point)) return {true, std::nullopt, false, false, true};

	const auto rects = TabRects(p, area);
	for (ui::Index i = 0; i < rects.size(); ++i)
	{
		const auto &r = rects[i];
		// バー外にはみ出した部分は当たり判定にしない
		const int left = std::max(r.rect.x, bar.rect.x);
		const int right = std::min(r.rect.x + r.rect.w, bar.rect.x + bar.rect.w);
		if (right <= left) continue;
		SDL3::Rect visible{left, r.rect.y, right - left, r.rect.h};
		if (visible.PointInRect(point)) return {true, i};
	}
	return {true, std::nullopt};
}

ui::Index AppLayout::TabInsertIndex(const Panel &p, PanelId id, const SDL3::Point &point,
									std::optional<ui::Index> skipIndex) const
{
	const auto area = PanelArea(id);
	const auto bar = TabBarArea(area);
	const int scroll = ClampTabScroll(p, area, p.TabScroll());
	int x = bar.rect.x + tabBarInset - scroll;
	const int y = bar.rect.y + tabBarInset;
	const int h = std::max(0, bar.rect.h - tabBarInset * 2);
	for (ui::Index i = 0; i < p.Tabs().size(); ++i)
	{
		const int tabW = TabWidth(p, i);
		if (skipIndex && i == *skipIndex)
		{
			x += tabW + tabBarInset;
			continue;
		}
		const SDL3::Rect rect{x, y, tabW, h};
		const int mid = rect.rect.x + rect.rect.w / 2;
		if (point.point.x < mid) return i;
		x += rect.rect.w + tabBarInset;
	}
	return p.Tabs().size();
}

int AppLayout::TabInsertX(const Panel &p, PanelId id, ui::Index insertIndex, std::optional<ui::Index> skipIndex) const
{
	const auto area = PanelArea(id);
	const auto bar = TabBarArea(area);
	const int scroll = ClampTabScroll(p, area, p.TabScroll());
	// バーが inset 2 つより狭くても lower > upper にならないようにする。
	const int minX = bar.rect.x + tabBarInset;
	const int maxX = std::max(minX, bar.rect.x + bar.rect.w - tabBarInset);
	const auto clampX = [minX, maxX](int x) { return std::clamp(x, minX, maxX); };

	int x = bar.rect.x + tabBarInset - scroll;
	ui::Index visiblePos = 0;
	ui::Index targetVisible = 0;
	bool found = false;
	for (ui::Index i = 0; i < p.Tabs().size(); ++i)
	{
		if (skipIndex && i == *skipIndex)
		{
			if (insertIndex == i)
			{
				targetVisible = visiblePos;
				found = true;
			}
			continue;
		}
		if (!found && i >= insertIndex)
		{
			targetVisible = visiblePos;
			found = true;
		}
		++visiblePos;
	}
	if (!found) targetVisible = visiblePos;

	visiblePos = 0;
	for (ui::Index i = 0; i < p.Tabs().size(); ++i)
	{
		const int tabW = TabWidth(p, i);
		if (skipIndex && i == *skipIndex)
		{
			x += tabW + tabBarInset;
			continue;
		}
		if (visiblePos == targetVisible) return clampX(x);
		x += tabW + tabBarInset;
		++visiblePos;
	}
	return clampX(x);
}
