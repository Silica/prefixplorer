#include "context_menu.h"

#include <algorithm>
#include <utility>

#include "settings.h"
#include "theme.h"

std::optional<ui::Index> ContextMenu::FirstEnabled() const
{
	for (ui::Index i = 0; i < items_.size(); ++i)
		if (Selectable(i)) return i;
	return std::nullopt;
}

std::optional<ui::Index> ContextMenu::NextEnabled(std::optional<ui::Index> from, int direction) const
{
	if (items_.empty()) return std::nullopt;
	const ui::Index count = items_.size();
	auto step = [count, direction](ui::Index index) {
		if (direction < 0) return index == 0 ? count - 1 : index - 1;
		return index + 1 == count ? ui::Index{0} : index + 1;
	};
	const ui::Index start = !from ? (direction < 0 ? count - 1 : ui::Index{0}) : step(*from);
	ui::Index index = start;
	for (ui::Count n = 0; n < count; ++n)
	{
		if (Selectable(index)) return index;
		index = step(index);
	}
	return std::nullopt;
}

std::optional<ui::Index> ContextMenu::IndexAt(float x, float y) const
{
	const auto point = ui::ToPoint(x, y);
	if (!bounds_.PointInRect(point)) return std::nullopt;
	const int local = point.point.y - bounds_.rect.y - border;
	for (ui::Index i = 0; i < offsets_.size(); ++i)
	{
		const int top = offsets_[i];
		const int bottom = i + 1 < offsets_.size() ? offsets_[i + 1] : bounds_.rect.h - 1;
		if (local >= top && local < bottom) return Selectable(i) ? std::optional<ui::Index>{i} : std::nullopt;
	}
	return std::nullopt;
}

void ContextMenu::Activate(std::optional<ui::Index> index)
{
	pressed_.reset();
	if (!index || !Selectable(*index)) return;
	auto action = std::move(items_[*index].action);
	Close();
	if (action) action();
}

void ContextMenu::Close()
{
	open_ = false;
	items_.clear();
	offsets_.clear();
	hover_.reset();
	pressed_.reset();
}

void ContextMenu::Open(const SDL3::Point &at, const SDL3::Rect &viewport, SDL3::TTF::Font *font, Items items)
{
	items_ = std::move(items);
	offsets_.clear();
	hover_.reset();
	pressed_.reset();
	open_ = false;
	if (items_.empty()) return;

	const auto &cfg = config::Current();
	itemHeight_ = config::LineHeight(font, cfg.menuItemPadding, cfg.menuMinItemHeight, cfg.menuFallbackItemHeight);

	int width = minWidth;
	int height = border * 2;
	offsets_.reserve(items_.size());
	for (const auto &item : items_)
	{
		offsets_.push_back(height);
		if (item.separator)
		{
			height += separatorHeight;
			continue;
		}
		width = std::max(width, TextWidth(font, item.label) + textPadding * 2 + border * 2);
		height += itemHeight_;
	}
	width = std::min(width, std::max(minSize, viewport.rect.w - margin * 2));
	height = std::min(height, std::max(minSize, viewport.rect.h - margin * 2));

	int x = at.point.x;
	int y = at.point.y;
	if (x + width > viewport.rect.x + viewport.rect.w - margin) x = at.point.x - width;
	if (y + height > viewport.rect.y + viewport.rect.h - margin) y = at.point.y - height;
	x = std::clamp(x, viewport.rect.x + margin,
				   std::max(viewport.rect.x + margin, viewport.rect.x + viewport.rect.w - width - margin));
	y = std::clamp(y, viewport.rect.y + margin,
				   std::max(viewport.rect.y + margin, viewport.rect.y + viewport.rect.h - height - margin));

	bounds_ = {x, y, width, height};
	open_ = true;
	hover_ = FirstEnabled();
}

bool ContextMenu::HandleEvent(const SDL_Event &event)
{
	if (!open_) return false;
	switch (event.type)
	{
	case SDL_EVENT_MOUSE_MOTION: hover_ = IndexAt(event.motion.x, event.motion.y); return true;
	case SDL_EVENT_MOUSE_BUTTON_DOWN: {
		const auto point = ui::ToPoint(event.button.x, event.button.y);
		if (event.button.button == SDL_BUTTON_RIGHT || !bounds_.PointInRect(point))
		{
			Close();
			return true;
		}
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			pressed_ = IndexAt(event.button.x, event.button.y);
			if (pressed_) hover_ = pressed_;
		}
		return true;
	}
	case SDL_EVENT_MOUSE_BUTTON_UP:
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			const auto released = IndexAt(event.button.x, event.button.y);
			const auto pressed = pressed_;
			pressed_.reset();
			if (pressed && released == pressed) Activate(pressed);
			else if (!released) Close();
		}
		return true;
	case SDL_EVENT_MOUSE_WHEEL: return true;
	case SDL_EVENT_KEY_DOWN:
		switch (event.key.key)
		{
		case SDLK_ESCAPE: Close(); return true;
		case SDLK_UP: hover_ = NextEnabled(hover_, -1); return true;
		case SDLK_DOWN: hover_ = NextEnabled(hover_, 1); return true;
		case SDLK_RETURN:
		case SDLK_KP_ENTER:
			if (hover_ >= 0) Activate(hover_);
			return true;
		default: return true; // メニュー表示中は下のUIへキーを渡さない
		}
	case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
		switch (event.gbutton.button)
		{
		case SDL_GAMEPAD_BUTTON_EAST: Close(); break;
		case SDL_GAMEPAD_BUTTON_DPAD_UP: hover_ = NextEnabled(hover_, -1); break;
		case SDL_GAMEPAD_BUTTON_DPAD_DOWN: hover_ = NextEnabled(hover_, 1); break;
		case SDL_GAMEPAD_BUTTON_SOUTH: Activate(hover_); break;
		default: break;
		}
		return true;
	case SDL_EVENT_TEXT_INPUT: return true;
	case SDL_EVENT_WINDOW_FOCUS_LOST:
	case SDL_EVENT_WINDOW_RESIZED: Close(); return true;
	default: return false;
	}
}

void ContextMenu::Draw(SDL3::Renderer &renderer, SDL3::TTF::Font *font, TextRenderer &textRenderer)
{
	if (!open_) return;
	auto clip = renderer.EnterClip(bounds_);
	renderer.SetDrawColor(Theme::BackGround);
	renderer.FillRect(bounds_);
	renderer.SetDrawColor(Theme::DisabledText);
	renderer.Rect(bounds_);

	for (ui::Index i = 0; i < items_.size(); ++i)
	{
		const int top = bounds_.rect.y + offsets_[i];
		const int bottom =
			i + 1 < offsets_.size() ? bounds_.rect.y + offsets_[i + 1] : bounds_.rect.y + bounds_.rect.h - border;
		const int height = bottom - top;
		if (items_[i].separator)
		{
			const auto lineY = ui::ToFloat(top + height / 2);
			renderer.SetDrawColor(Theme::DisabledText);
			renderer.Line({ui::ToFloat(bounds_.rect.x + lineInset), lineY},
						  {ui::ToFloat(bounds_.rect.x + bounds_.rect.w - lineInset), lineY});
			continue;
		}

		const bool hot = hover_ && *hover_ == i;
		renderer.SetDrawColor(hot ? Theme::FocusedTextBackGround : Theme::BackGround);
		renderer.FillRect(SDL3::Rect{bounds_.rect.x + hoverInset, top, bounds_.rect.w - hoverInset * 2, height});

		const SDL3::Color &color = !items_[i].enabled ? Theme::DisabledText : (hot ? Theme::FocusedText : Theme::Text);
		textRenderer.Draw(renderer, font, items_[i].label,
						  {bounds_.rect.x + textPadding, top + std::max(0, height - itemHeight_) / 2 + textInsetY},
						  color);
	}
}
