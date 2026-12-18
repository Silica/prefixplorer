#include "tab_drag_controller.h"

#include <algorithm>
#include <utility>

#include "text_renderer.h"
#include "theme.h"

bool TabDragController::Begin(std::array<Panel, PanelCount> &panels, PanelId id, const SDL3::Point &point,
							  const AppLayout &layout, const SyncPanelFn &syncPanel)
{
	auto &p = panels[ToIndex(id)];
	const auto hit = layout.TabIndexAt(p, id, point);
	if (!hit.onBar || !hit.tab) return false;
	p.Focus(*hit.tab);
	// フォーカス移動でスクロールが動くなら、ゴーストの基準位置も合わせてから取る。
	if (syncPanel) syncPanel(id);

	state_ = State{};
	state_.armed = true;
	state_.start = point;
	state_.mouse = point;
	state_.sourcePanel = id;
	state_.sourceIndex = *hit.tab;
	state_.hoverPanel = id;
	state_.insertIndex = *hit.tab;
	const auto rects = layout.TabRects(p, layout.PanelArea(id));
	if (*hit.tab < rects.size())
	{
		state_.sourceRect = rects[*hit.tab];
		state_.ghostOffset = {state_.sourceRect.rect.x - point.point.x, state_.sourceRect.rect.y - point.point.y};
	}
	return true;
}

void TabDragController::UpdateTarget(const std::array<Panel, PanelCount> &panels, const SDL3::Point &point,
									 const AppLayout &layout)
{
	state_.mouse = point;
	state_.validTarget = false;
	state_.overContent = false;
	for (const auto id : {PanelId::Left, PanelId::Right, PanelId::Bottom})
	{
		const auto area = layout.PanelArea(id);
		if (!area.PointInRect(point)) continue;
		state_.hoverPanel = id;
		state_.validTarget = true;
		const auto bar = layout.TabBarArea(area);
		const auto content = layout.ContentArea(area);
		if (bar.PointInRect(point))
		{
			std::optional<ui::Index> skip =
				(id == state_.sourcePanel) ? std::optional<ui::Index>(state_.sourceIndex) : std::nullopt;
			state_.insertIndex = layout.TabInsertIndex(panels[ToIndex(id)], id, point, skip);
			state_.overContent = false;
		}
		else if (content.PointInRect(point))
		{
			state_.insertIndex = panels[ToIndex(id)].Tabs().size();
			state_.overContent = true;
		}
		else
		{
			// パネル内だがバー/内容外（境界など）: 末尾扱い
			state_.insertIndex = panels[ToIndex(id)].Tabs().size();
			state_.overContent = true;
		}
		return;
	}
}

bool TabDragController::Update(const std::array<Panel, PanelCount> &panels, const SDL3::Point &point,
							   const AppLayout &layout, int dragThreshold)
{
	if (!state_.armed && !state_.active) return false;
	if (!state_.active)
	{
		const int dx = point.point.x - state_.start.point.x;
		const int dy = point.point.y - state_.start.point.y;
		if (dx * dx + dy * dy >= dragThreshold * dragThreshold) state_.active = true;
	}
	if (state_.active)
	{
		UpdateTarget(panels, point, layout);
		return true;
	}
	return false;
}

TabDragController::Result TabDragController::Finish(std::array<Panel, PanelCount> &panels, const SDL3::Point &point,
													const AppLayout &layout, const FallbackFactory &makeFallback)
{
	UpdateTarget(panels, point, layout);
	const auto drag = state_;
	state_ = {};
	Result result;
	if (drag.armed || drag.active) result.consumed = true;
	if (!drag.active || !drag.validTarget) return result;
	auto &src = panels[ToIndex(drag.sourcePanel)];
	if (drag.sourceIndex >= src.Tabs().size()) return result;

	if (drag.sourcePanel == drag.hoverPanel)
	{
		ui::Index to = drag.insertIndex;
		// TabInsertIndex は元配列基準。MoveTab が from除去後の調整をする。
		if (to > src.Tabs().size()) to = src.Tabs().size();
		const ui::Index movedTo = src.MoveTab(drag.sourceIndex, to);
		(void)movedTo;
		result.changed = true;
		return result;
	}

	// パネル間移動
	Tab moved = src.TakeTab(drag.sourceIndex);
	if (src.Tabs().empty())
	{
		Tab fallback = makeFallback ? makeFallback(drag.sourcePanel, moved) : Tab{};
		src.EnsureNotEmpty(std::move(fallback));
	}

	auto &dst = panels[ToIndex(drag.hoverPanel)];
	ui::Index insert = drag.overContent ? dst.Tabs().size() : drag.insertIndex;
	if (insert > dst.Tabs().size()) insert = dst.Tabs().size();
	dst.InsertTab(insert, std::move(moved));
	result.changed = true;
	result.focusChanged = true;
	result.focusPanel = drag.hoverPanel;
	return result;
}

void TabDragController::Draw(SDL3::Renderer &r, const std::array<Panel, PanelCount> &panels, SDL3::TTF::Font *font,
							 TextRenderer &textRenderer, const AppLayout &layout) const
{
	if (!state_.active) return;

	if (state_.validTarget)
	{
		const auto dstArea = layout.PanelArea(state_.hoverPanel);
		if (state_.overContent)
		{
			// 内容領域ドロップ: パネル枠をハイライト
			r.SetDrawColor(Theme::FocusedText);
			r.Rect(dstArea);
			auto inner = dstArea;
			inner.rect.x += 1;
			inner.rect.y += 1;
			inner.rect.w -= 2;
			inner.rect.h -= 2;
			if (inner.rect.w > 0 && inner.rect.h > 0)
			{
				r.SetDrawColor(Theme::DisabledText);
				r.Rect(inner);
			}
		}
		else
		{
			// タブバーへの挿入キャレット
			const auto bar = layout.TabBarArea(dstArea);
			std::optional<ui::Index> skip =
				(state_.hoverPanel == state_.sourcePanel) ? std::optional<ui::Index>(state_.sourceIndex) : std::nullopt;
			const int x =
				layout.TabInsertX(panels[ToIndex(state_.hoverPanel)], state_.hoverPanel, state_.insertIndex, skip);
			r.SetDrawColor(Theme::FocusedText);
			r.FillRect(SDL3::Rect{x - 1, bar.rect.y + 2, 3, std::max(0, bar.rect.h - 4)});
		}
	}

	// ゴースト（ラベル付き）
	const auto &src = panels[ToIndex(state_.sourcePanel)];
	if (state_.sourceIndex >= src.Tabs().size()) return;
	const auto &tab = src.Tabs()[state_.sourceIndex];
	const auto label = AppLayout::TabDisplayLabel(tab, state_.sourceIndex);
	const int tabH = std::max(0, layout.TabBarHeight() - AppLayout::tabBarInset * 2);
	const int tabW = std::max(AppLayout::tabMinWidth, TextWidth(font, label) + AppLayout::tabLabelPadding);
	SDL3::Rect ghost{state_.mouse.point.x + state_.ghostOffset.point.x,
					 state_.mouse.point.y + state_.ghostOffset.point.y, tabW, tabH};
	r.SetDrawColor(Theme::FocusedTextBackGround);
	r.FillRect(ghost);
	r.SetDrawColor(Theme::FocusedText);
	r.Rect(ghost);
	textRenderer.Draw(r, font, label,
					  {ghost.rect.x + AppLayout::tabTextInsetX, ghost.rect.y + AppLayout::tabTextInsetY},
					  Theme::FocusedText);
}
