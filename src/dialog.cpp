#include "dialog.h"

#include <algorithm>
#include <cstddef>
#include <utility>

#include "settings.h"
#include "theme.h"

std::vector<std::string> Dialog::SplitLines(std::string_view text)
{
	std::vector<std::string> lines;
	std::size_t begin = 0;
	for (std::size_t i = 0; i <= text.size(); ++i)
	{
		if (i == text.size() || text[i] == '\n')
		{
			lines.emplace_back(text.substr(begin, i - begin));
			begin = i + 1;
		}
	}
	if (lines.empty()) lines.emplace_back();
	return lines;
}

int Dialog::LineHeight(SDL3::TTF::Font *font) const
{
	const auto &cfg = config::Current();
	return config::LineHeight(font, cfg.lineGap, cfg.minLineHeight, cfg.fallbackLineHeight);
}

std::optional<ui::Index> Dialog::DefaultButton() const
{
	for (ui::Index i = 0; i < buttons_.size(); ++i)
		if (buttons_[i].enabled && buttons_[i].kind == ButtonKind::Default) return i;
	for (ui::Index i = 0; i < buttons_.size(); ++i)
		if (buttons_[i].enabled) return i;
	return std::nullopt;
}

std::optional<ui::Index> Dialog::CancelButton() const
{
	for (ui::Index i = 0; i < buttons_.size(); ++i)
		if (buttons_[i].kind == ButtonKind::Cancel) return i;
	return std::nullopt;
}

std::optional<ui::Index> Dialog::NextEnabled(std::optional<ui::Index> from, int direction) const
{
	if (buttons_.empty()) return std::nullopt;
	const ui::Index count = buttons_.size();
	auto step = [count, direction](ui::Index index) {
		if (direction < 0) return index == 0 ? count - 1 : index - 1;
		return index + 1 == count ? ui::Index{0} : index + 1;
	};
	ui::Index start = !from ? (direction < 0 ? count - 1 : ui::Index{0}) : step(*from);
	ui::Index index = start;
	for (ui::Count n = 0; n < count; ++n)
	{
		if (buttons_[index].enabled) return index;
		index = step(index);
	}
	return std::nullopt;
}

std::optional<ui::Index> Dialog::ButtonAt(const SDL3::Point &point) const
{
	for (ui::Index i = 0; i < buttonBounds_.size(); ++i)
		if (buttonBounds_[i].PointInRect(point) && buttons_[i].enabled) return i;
	return std::nullopt;
}

void Dialog::Activate(std::optional<ui::Index> index)
{
	pressed_.reset();
	if (!index || *index >= buttons_.size() || !buttons_[*index].enabled) return;
	auto action = std::move(buttons_[*index].action);
	Close();
	if (action) action();
}

void Dialog::Layout(const SDL3::Rect &viewport, SDL3::TTF::Font *font)
{
	layoutDirty_ = false;
	layoutViewport_ = viewport;
	layoutFont_ = font;

	const int lineHeight = LineHeight(font);
	int width = dialogMinWidth;
	for (const auto &line : lines_) width = std::max(width, TextWidth(font, line) + bodyPaddingX * 2);
	if (!title_.empty()) width = std::max(width, TextWidth(font, title_) + bodyPaddingX * 2);
	if (progress_.visible && !progress_.label.empty())
		width = std::max(width, TextWidth(font, progress_.label) + bodyPaddingX * 2);

	int buttonsWidth = 0;
	buttonBounds_.clear();
	buttonBounds_.resize(buttons_.size());
	for (ui::Index i = 0; i < buttons_.size(); ++i)
	{
		const int w = std::max(buttonMinWidth, TextWidth(font, buttons_[i].label) + buttonPaddingX * 2);
		buttonBounds_[i] = {0, 0, w, lineHeight + 8};
		buttonsWidth += w;
		if (i + 1 < buttons_.size()) buttonsWidth += buttonGap;
	}
	width = std::max(width, buttonsWidth + bodyPaddingX * 2);
	width = std::min(dialogMaxWidth, std::max(dialogMinWidth, width));
	width = std::min(width, std::max(dialogMinWidth, viewport.rect.w - dialogMargin * 2));

	const auto lineBlock = [lineHeight](ui::Count count) {
		if (count == 0) return 0;
		return ui::ToDelta(count) * lineHeight + (count > 1 ? ui::ToDelta(count - 1) * lineGap : 0);
	};

	const int headerHeight = border * 2 + titlePaddingY * 2 + lineHeight + bodyPaddingY;
	const int progressArea =
		progress_.visible ? progressGap + (!progress_.label.empty() ? lineHeight + 2 : 0) + progressHeight : 0;
	const int inputArea = inputEnabled_ ? inputGap + lineHeight + inputPaddingY * 2 : 0;
	const int buttonsArea = buttons_.empty() ? 0 : buttonAreaPadding + lineHeight + 8 + buttonAreaPadding;
	const int fixedHeight = headerHeight + progressArea + inputArea + bodyPaddingY + buttonsArea;

	const ui::Count totalLines = lines_.size();
	int height = fixedHeight + lineBlock(totalLines);
	visibleLineCount_ = totalLines;

	// ビューポートを超えるメッセージは、進捗とボタンを残して本文だけスクロール可能にする。
	// ボタンが画面外に出てモーダルから抜けられなくなるのを防ぐ。
	const int available = std::max(0, viewport.rect.h - dialogMargin * 2);
	if (height > available)
	{
		const int lineSpace = std::max(0, available - fixedHeight);
		const int denominator = lineHeight + lineGap;
		int fit = denominator > 0 ? (lineSpace + lineGap) / denominator : 0;
		fit = std::clamp(fit, 0, ui::ToDelta(totalLines));
		visibleLineCount_ = ui::ToCount(fit);
		height = fixedHeight + lineBlock(visibleLineCount_);
		height = std::min(height, available);
	}

	if (totalLines <= visibleLineCount_) firstVisibleLine_ = 0;
	else firstVisibleLine_ = std::min(firstVisibleLine_, totalLines - visibleLineCount_);

	const int x = viewport.rect.x + (viewport.rect.w - width) / 2;
	const int y = viewport.rect.y + std::max(0, (viewport.rect.h - height) / 2);
	bounds_ = {x, y, width, height};

	if (inputEnabled_)
	{
		const int inputY = bounds_.rect.y + bounds_.rect.h -
						   (buttons_.empty() ? 0 : (buttonAreaPadding + lineHeight + 8 + buttonAreaPadding)) -
						   bodyPaddingY - (lineHeight + inputPaddingY * 2);
		inputBounds_ = {bounds_.rect.x + bodyPaddingX, inputY, std::max(0, bounds_.rect.w - bodyPaddingX * 2),
						lineHeight + inputPaddingY * 2};
	}
	else
	{
		inputBounds_ = {0, 0, 0, 0};
	}

	if (!buttons_.empty())
	{
		int total = 0;
		for (ui::Index i = 0; i < buttonBounds_.size(); ++i)
		{
			total += buttonBounds_[i].rect.w;
			if (i + 1 < buttonBounds_.size()) total += buttonGap;
		}
		int bx = bounds_.rect.x + bounds_.rect.w - bodyPaddingX - total;
		const int by = bounds_.rect.y + bounds_.rect.h - buttonAreaPadding - (lineHeight + 8);
		for (ui::Index i = 0; i < buttonBounds_.size(); ++i)
		{
			buttonBounds_[i].rect.x = bx;
			buttonBounds_[i].rect.y = by;
			bx += buttonBounds_[i].rect.w + buttonGap;
		}
	}
}

void Dialog::ScrollLines(ui::Delta delta)
{
	if (visibleLineCount_ == 0) return;
	const auto maxScroll = ui::MaxScroll(lines_.size(), visibleLineCount_);
	firstVisibleLine_ = ui::Shift(firstVisibleLine_, delta, maxScroll);
}

void Dialog::EnsureCaretVisible(SDL3::TTF::Font *font)
{
	if (!inputEnabled_ || !font) return;
	input_.EnsureCaretVisible(font, std::max(0, inputBounds_.rect.w - inputPaddingX * 2), 24);
}

void Dialog::MoveCaretToInputPoint(const SDL3::Point &point, SDL3::TTF::Font *font)
{
	if (!font) return;
	input_.HandleClickLocalX(point.point.x - inputBounds_.rect.x - inputPaddingX, font,
							 std::max(0, inputBounds_.rect.w - inputPaddingX * 2), 24);
}

void Dialog::Close()
{
	open_ = false;
	title_.clear();
	lines_.clear();
	buttons_.clear();
	buttonBounds_.clear();
	progress_ = Progress{};
	hover_.reset();
	pressed_.reset();
	focused_.reset();
	// input_ は呼び出し元がボタン action から結果を読むために保持する。
	inputEnabled_ = false;
	inputBounds_ = {0, 0, 0, 0};
	layoutDirty_ = true;
	layoutFont_ = nullptr;
	firstVisibleLine_ = 0;
	visibleLineCount_ = 0;
}

void Dialog::Open(std::string title, std::string message, std::vector<Button> buttons, const SDL3::Rect &viewport,
				  SDL3::TTF::Font *font, Progress progress)
{
	title_ = std::move(title);
	lines_ = SplitLines(message);
	buttons_ = std::move(buttons);
	progress_ = std::move(progress);
	open_ = true;
	inputEnabled_ = false;
	// inputText_は閉じても保持しない（結果はaction内で読む想定）。
	input_.Clear();
	pressed_.reset();
	hover_.reset();
	focused_ = DefaultButton();
	firstVisibleLine_ = 0;
	Layout(viewport, font);
}

void Dialog::Open(std::string title, std::string message, std::vector<Button> buttons, const SDL3::Rect &viewport,
				  SDL3::TTF::Font *font)
{ Open(std::move(title), std::move(message), std::move(buttons), viewport, font, Progress{}); }

void Dialog::OpenInput(std::string title, std::string message, std::string initialValue, std::vector<Button> buttons,
					   const SDL3::Rect &viewport, SDL3::TTF::Font *font)
{
	title_ = std::move(title);
	lines_ = SplitLines(message);
	buttons_ = std::move(buttons);
	progress_ = Progress{};
	open_ = true;
	inputEnabled_ = true;
	input_.SetText(std::move(initialValue), true);
	pressed_.reset();
	hover_.reset();
	focused_ = DefaultButton();
	firstVisibleLine_ = 0;
	Layout(viewport, font);
	EnsureCaretVisible(font);
}

void Dialog::SetMessage(std::string message, const SDL3::Rect &viewport, SDL3::TTF::Font *font)
{
	if (!open_) return;
	lines_ = SplitLines(message);
	firstVisibleLine_ = 0;
	Layout(viewport, font);
}

void Dialog::SetProgress(float value, std::string label, bool visible)
{
	if (!open_) return;
	// 値の更新だけではレイアウトは変わらないため、再計算を要求しない。
	const bool relayout = progress_.visible != visible || (!label.empty() && progress_.label != label);
	progress_.visible = visible;
	progress_.indeterminate = false;
	progress_.value = std::clamp(value, 0.0f, 1.0f);
	if (!label.empty() || !visible) progress_.label = std::move(label);
	if (relayout) layoutDirty_ = true;
}

void Dialog::SetIndeterminateProgress(std::string label, bool visible)
{
	if (!open_) return;
	const bool relayout = progress_.visible != visible || (!label.empty() && progress_.label != label);
	progress_.visible = visible;
	progress_.indeterminate = visible;
	if (!label.empty() || !visible) progress_.label = std::move(label);
	if (relayout) layoutDirty_ = true;
}

void Dialog::SetButtons(std::vector<Button> buttons, const SDL3::Rect &viewport, SDL3::TTF::Font *font)
{
	if (!open_) return;
	buttons_ = std::move(buttons);
	focused_ = DefaultButton();
	Layout(viewport, font);
}

bool Dialog::HandleEvent(const SDL_Event &event)
{
	if (!open_) return false;
	switch (event.type)
	{
	case SDL_EVENT_MOUSE_MOTION: hover_ = ButtonAt(ui::ToPoint(event.motion.x, event.motion.y)); return true;
	case SDL_EVENT_MOUSE_BUTTON_DOWN: {
		const auto point = ui::ToPoint(event.button.x, event.button.y);
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			pressed_ = ButtonAt(point);
			if (pressed_) focused_ = pressed_;
			if (inputEnabled_ && inputBounds_.PointInRect(point) && layoutFont_)
				MoveCaretToInputPoint(point, layoutFont_);
		}
		return true;
	}
	case SDL_EVENT_MOUSE_BUTTON_UP:
		if (event.button.button == SDL_BUTTON_LEFT)
		{
			const auto released = ButtonAt(ui::ToPoint(event.button.x, event.button.y));
			const auto pressed = pressed_;
			pressed_.reset();
			if (pressed && released == pressed) Activate(pressed);
		}
		return true;
	case SDL_EVENT_MOUSE_WHEEL:
		if (inputEnabled_) return true;
		ScrollLines(-ui::WheelDelta(event));
		return true;
	case SDL_EVENT_KEY_DOWN:
		if (inputEnabled_)
		{
			const bool ctrl = (event.key.mod & SDL_KMOD_CTRL) != 0;
			switch (event.key.key)
			{
			case SDLK_ESCAPE: {
				const auto cancel = CancelButton();
				if (cancel) Activate(cancel);
				return true;
			}
			case SDLK_RETURN:
			case SDLK_KP_ENTER: Activate(focused_ ? focused_ : DefaultButton()); return true;
			case SDLK_TAB: focused_ = NextEnabled(focused_, (event.key.mod & SDL_KMOD_SHIFT) ? -1 : 1); return true;
			case SDLK_C:
				if (ctrl) SDL3::SDL::Clipboard::SetText(input_.Text().c_str());
				return true;
			case SDLK_X:
				if (ctrl)
				{
					SDL3::SDL::Clipboard::SetText(input_.Text().c_str());
					input_.Clear();
					layoutDirty_ = true;
				}
				return true;
			case SDLK_A:
				if (ctrl)
				{
					// 単一行入力では全選択の視覚状態を持たないが、Ctrl+A後の入力置換を自然にする。
					// 次の文字入力/貼り付けで全置換されるよう、選択未実装の代わりに何もしない。
				}
				return true;
			default: break;
			}
			const auto edit = input_.HandleEvent(event);
			if (edit.handled)
			{
				if (edit.textChanged) layoutDirty_ = true;
				EnsureCaretVisible(layoutFont_);
				return true;
			}
			return true;
		}
		switch (event.key.key)
		{
		case SDLK_PAGEUP: ScrollLines(-ui::ToDelta(visibleLineCount_)); return true;
		case SDLK_PAGEDOWN: ScrollLines(ui::ToDelta(visibleLineCount_)); return true;
		case SDLK_HOME: firstVisibleLine_ = 0; return true;
		case SDLK_END: firstVisibleLine_ = ui::MaxScroll(lines_.size(), visibleLineCount_); return true;
		case SDLK_ESCAPE: {
			const auto cancel = CancelButton();
			if (cancel) Activate(cancel);
			return true;
		}
		case SDLK_RETURN:
		case SDLK_KP_ENTER: Activate(focused_ ? focused_ : DefaultButton()); return true;
		case SDLK_TAB:
		case SDLK_RIGHT:
		case SDLK_DOWN: focused_ = NextEnabled(focused_, 1); return true;
		case SDLK_LEFT:
		case SDLK_UP: focused_ = NextEnabled(focused_, -1); return true;
		default: return true;
		}
	case SDL_EVENT_TEXT_INPUT:
		if (inputEnabled_)
		{
			const auto edit = input_.HandleEvent(event);
			if (edit.textChanged) layoutDirty_ = true;
			EnsureCaretVisible(layoutFont_);
		}
		return true;
	case SDL_EVENT_WINDOW_RESIZED:
	case SDL_EVENT_WINDOW_FOCUS_LOST: return true;
	default: return false;
	}
}

void Dialog::Draw(SDL3::Renderer &renderer, SDL3::TTF::Font *font, TextRenderer &textRenderer,
				  const SDL3::Rect &viewport)
{
	if (!open_) return;
	// 内容・フォントが同じなら毎フレームの再計測を避ける。サイズ変更だけは追従する。
	if (layoutDirty_ || layoutFont_ != font || !(layoutViewport_ == viewport)) Layout(viewport, font);
	if (bounds_.rect.w <= 0 || bounds_.rect.h <= 0) return;

	// 背景を少し暗くしてモーダルであることを示す
	renderer.SetDrawBlendMode(SDL3::BlendMode::Blend);
	renderer.SetDrawColor(SDL3::Color{0, 0, 0, 160});
	renderer.FillRect(viewport);
	renderer.SetDrawBlendMode(SDL3::BlendMode::None);

	// 影
	auto shadow = bounds_;
	shadow.rect.x += 4;
	shadow.rect.y += 4;
	renderer.SetDrawBlendMode(SDL3::BlendMode::Blend);
	renderer.SetDrawColor(SDL3::Color{0, 0, 0, 80});
	renderer.FillRect(shadow);
	renderer.SetDrawBlendMode(SDL3::BlendMode::None);

	renderer.SetDrawColor(Theme::BackGround);
	renderer.FillRect(bounds_);

	const int lineHeight = LineHeight(font);
	const int titleHeight = lineHeight + titlePaddingY * 2;
	if (!title_.empty())
	{
		renderer.SetDrawColor(Theme::FocusedTextBackGround);
		renderer.FillRect(
			SDL3::Rect{bounds_.rect.x + 1, bounds_.rect.y + 1, std::max(0, bounds_.rect.w - 2), titleHeight});
	}

	// 太めの枠線で視認性を確保
	for (int i = 0; i < 2; ++i)
	{
		auto r = bounds_;
		r.rect.x += i;
		r.rect.y += i;
		r.rect.w -= i * 2;
		r.rect.h -= i * 2;
		if (r.rect.w <= 0 || r.rect.h <= 0) break;
		renderer.SetDrawColor(i == 0 ? Theme::FocusedText : Theme::DisabledText);
		renderer.Rect(r);
	}

	int y = bounds_.rect.y + titlePaddingY;
	if (!title_.empty())
	{
		textRenderer.Draw(renderer, font, title_, {bounds_.rect.x + bodyPaddingX, y}, Theme::FocusedText);
		y += lineHeight + titlePaddingY;
		renderer.SetDrawColor(Theme::DisabledText);
		renderer.Line(ui::ToFPoint({bounds_.rect.x + 1, y}), ui::ToFPoint({bounds_.rect.x + bounds_.rect.w - 1, y}));
		y += bodyPaddingY;
	}
	else y += bodyPaddingY;

	const int bodyTop = y;
	const ui::Index first = firstVisibleLine_;
	const ui::Index last = std::min(lines_.size(), first + visibleLineCount_);
	for (ui::Index i = first; i < last; ++i)
	{
		textRenderer.Draw(renderer, font, lines_[i], {bounds_.rect.x + bodyPaddingX, y}, Theme::Text);
		y += lineHeight;
		if (i + 1 < last) y += lineGap;
	}

	// 続きがあることを示す細いスクロールバー。本文の右余白に収める。
	if (lines_.size() > visibleLineCount_ && visibleLineCount_ > 0)
	{
		const int trackHeight = ui::ToDelta(visibleLineCount_) * lineHeight +
								(visibleLineCount_ > 1 ? ui::ToDelta(visibleLineCount_ - 1) * lineGap : 0);
		const int total = std::max(1, ui::ToDelta(lines_.size()));
		const int minThumb = std::min(8, trackHeight);
		const int thumbHeight = std::clamp(trackHeight * ui::ToDelta(visibleLineCount_) / total, minThumb, trackHeight);
		const auto maxScroll = ui::MaxScroll(lines_.size(), visibleLineCount_);
		const int travel = std::max(0, trackHeight - thumbHeight);
		const int thumbY =
			bodyTop + (maxScroll > 0 ? travel * ui::ToDelta(firstVisibleLine_) / ui::ToDelta(maxScroll) : 0);
		renderer.SetDrawColor(Theme::DisabledText);
		renderer.FillRect(SDL3::Rect{bounds_.rect.x + bounds_.rect.w - 8, thumbY, 4, thumbHeight});
	}

	if (progress_.visible)
	{
		y += progressGap;
		if (!progress_.label.empty())
		{
			textRenderer.Draw(renderer, font, progress_.label, {bounds_.rect.x + bodyPaddingX, y}, Theme::DisabledText);
			y += lineHeight + 2;
		}
		const SDL3::Rect bar{bounds_.rect.x + bodyPaddingX, y, bounds_.rect.w - bodyPaddingX * 2, progressHeight};
		renderer.SetDrawColor(Theme::FocusedTextBackGround);
		renderer.FillRect(bar);
		renderer.SetDrawColor(Theme::DisabledText);
		renderer.Rect(bar);
		if (progress_.indeterminate)
		{
			const int w = std::max(24, bar.rect.w / 4);
			const int range = std::max(1, bar.rect.w - w - 2);
			const int phase = static_cast<int>((SDL_GetTicks() / 8) % static_cast<Uint64>(range * 2));
			const int offset = phase <= range ? phase : range * 2 - phase;
			renderer.SetDrawColor(Theme::FocusedText);
			renderer.FillRect(SDL3::Rect{bar.rect.x + 1 + offset, bar.rect.y + 1, w, bar.rect.h - 2});
		}
		else
		{
			const int fill = std::clamp(static_cast<int>(ui::ToFloat(bar.rect.w - 2) * progress_.value), 0,
										std::max(0, bar.rect.w - 2));
			if (fill > 0)
			{
				renderer.SetDrawColor(Theme::FocusedText);
				renderer.FillRect(SDL3::Rect{bar.rect.x + 1, bar.rect.y + 1, fill, bar.rect.h - 2});
			}
		}
	}

	// 入力欄
	if (inputEnabled_)
	{
		EnsureCaretVisible(font);
		const auto &box = inputBounds_;
		renderer.SetDrawColor(Theme::BackGround);
		renderer.FillRect(box);
		renderer.SetDrawColor(Theme::FocusedText);
		renderer.Rect(box);
		{
			auto clip = renderer.EnterClip({box.rect.x + inputPaddingX, box.rect.y + inputPaddingY,
											std::max(0, box.rect.w - inputPaddingX * 2),
											std::max(0, box.rect.h - inputPaddingY * 2)});
			const int textX = box.rect.x + inputPaddingX - ui::ToDelta(input_.ScrollX());
			const int textY = box.rect.y + inputPaddingY;
			if (!input_.Text().empty()) textRenderer.Draw(renderer, font, input_.Text(), {textX, textY}, Theme::Text);
			const int caretX = box.rect.x + inputPaddingX + input_.CaretX(font);
			renderer.SetDrawColor(Theme::FocusedText);
			renderer.FillRect(SDL3::Rect{caretX, box.rect.y + inputPaddingY, 2, std::max(2, lineHeight - 2)});
		}
	}

	for (ui::Index i = 0; i < buttons_.size(); ++i)
	{
		const auto &rect = buttonBounds_[i];
		const bool hot = hover_ && *hover_ == i;
		const bool focus = focused_ && *focused_ == i;
		const bool def = buttons_[i].kind == ButtonKind::Default;
		renderer.SetDrawColor(hot ? Theme::FocusedTextBackGround : Theme::BackGround);
		renderer.FillRect(rect);
		renderer.SetDrawColor(!buttons_[i].enabled ? Theme::DisabledText
							  : focus || def       ? Theme::FocusedText
												   : Theme::DisabledText);
		renderer.Rect(rect);
		if (focus)
		{
			auto inner = rect;
			inner.rect.x += 2;
			inner.rect.y += 2;
			inner.rect.w -= 4;
			inner.rect.h -= 4;
			if (inner.rect.w > 0 && inner.rect.h > 0) renderer.Rect(inner);
		}
		const SDL3::Color &color =
			!buttons_[i].enabled ? Theme::DisabledText : (hot || focus || def ? Theme::FocusedText : Theme::Text);
		const int textW = TextWidth(font, buttons_[i].label);
		textRenderer.Draw(renderer, font, buttons_[i].label,
						  {rect.rect.x + (rect.rect.w - textW) / 2, rect.rect.y + (rect.rect.h - lineHeight) / 2 + 1},
						  color);
	}
}
