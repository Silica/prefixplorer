#pragma once

#include <algorithm>
#include <optional>

#include "SDL3-wrapper/SDL3.h"

#include "theme.h"
#include "ui_types.h"

// 小さな画面向けの最小限のスクロールバー。
// 描画と当たり判定だけを持ち、スクロール状態自体は各ビューが所有する。
struct ScrollBar
{
	static constexpr int thickness = 4; // ピクセル。小さな画面で邪魔にならない幅
	static constexpr int minThumb = 12;
	static constexpr int margin = 1;

	struct Layout
	{
		SDL3::Rect track{0, 0, 0, 0};
		SDL3::Rect thumb{0, 0, 0, 0};
		ui::Index maxScroll = 0;
		bool visible = false;
	};

	static Layout Vertical(const SDL3::Rect &area, ui::Index total, ui::Count visibleRows, ui::Index scroll)
	{
		Layout layout;
		layout.maxScroll = ui::MaxScroll(total, visibleRows);
		if (area.rect.w <= 0 || area.rect.h <= 0 || visibleRows == 0 || total <= visibleRows) return layout;
		layout.visible = true;
		const int h = std::max(0, area.rect.h - margin * 2);
		layout.track = {area.rect.x + area.rect.w - thickness - margin, area.rect.y + margin, thickness, h};
		const int thumbH = std::clamp(
			static_cast<int>(static_cast<int64_t>(h) * static_cast<int64_t>(visibleRows) / static_cast<int64_t>(total)),
			minThumb, h);
		const int range = std::max(0, h - thumbH);
		const int top = range == 0 ? 0
								   : static_cast<int>(static_cast<int64_t>(range) * static_cast<int64_t>(scroll) /
													  static_cast<int64_t>(layout.maxScroll));
		layout.thumb = {layout.track.rect.x, layout.track.rect.y + top, thickness, thumbH};
		return layout;
	}

	static Layout Horizontal(const SDL3::Rect &area, int totalWidth, int visibleWidth, int scroll)
	{
		Layout layout;
		const int maxScroll = std::max(0, totalWidth - visibleWidth);
		layout.maxScroll = ui::ToCount(maxScroll);
		if (area.rect.w <= 0 || area.rect.h <= 0 || visibleWidth <= 0 || totalWidth <= visibleWidth) return layout;
		layout.visible = true;
		const int w = std::max(0, area.rect.w - margin * 2);
		layout.track = {area.rect.x + margin, area.rect.y + area.rect.h - thickness - margin, w, thickness};
		const int thumbW =
			std::clamp(static_cast<int>(static_cast<int64_t>(w) * visibleWidth / totalWidth), minThumb, w);
		const int range = std::max(0, w - thumbW);
		const int left = range == 0 ? 0 : static_cast<int>(static_cast<int64_t>(range) * scroll / maxScroll);
		layout.thumb = {layout.track.rect.x + left, layout.track.rect.y, thumbW, thickness};
		return layout;
	}

	// クリック位置に対応するスクロール位置を返す。バー外なら nullopt。
	static std::optional<ui::Index> ScrollFromClickY(const Layout &layout, int y)
	{
		if (!layout.visible || layout.maxScroll == 0) return std::nullopt;
		const int h = layout.track.rect.h;
		const int thumbH = layout.thumb.rect.h;
		const int range = std::max(0, h - thumbH);
		if (range <= 0) return std::nullopt;
		// クリック位置をつまみの中心に合わせる。
		const int local = std::clamp(y - layout.track.rect.y - thumbH / 2, 0, range);
		const auto scroll = static_cast<ui::Index>(
			(static_cast<int64_t>(local) * static_cast<int64_t>(layout.maxScroll) + range / 2) / range);
		return std::min(scroll, layout.maxScroll);
	}

	static std::optional<int> ScrollFromClickX(const Layout &layout, int x)
	{
		if (!layout.visible || layout.maxScroll == 0) return std::nullopt;
		const int w = layout.track.rect.w;
		const int thumbW = layout.thumb.rect.w;
		const int range = std::max(0, w - thumbW);
		if (range <= 0) return std::nullopt;
		const int local = std::clamp(x - layout.track.rect.x - thumbW / 2, 0, range);
		const auto scroll = static_cast<ui::Index>(
			(static_cast<int64_t>(local) * static_cast<int64_t>(layout.maxScroll) + range / 2) / range);
		return ui::ToDelta(std::min(scroll, layout.maxScroll));
	}

	static void Draw(SDL3::Renderer &renderer, const Layout &layout, bool active)
	{
		if (!layout.visible) return;
		const auto &thumb = active ? Theme::FocusedText : Theme::DisabledText;
		renderer.SetDrawColor(Theme::FocusedTextBackGround);
		renderer.FillRect(layout.track);
		renderer.SetDrawColor(thumb);
		renderer.FillRect(layout.thumb);
	}
};
