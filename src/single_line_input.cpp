#include "single_line_input.h"

#include <SDL3/SDL_clipboard.h>

#include <algorithm>
#include <utility>

#include "SDL3-wrapper/SDL3.h"

void SingleLineInput::ClampCaret()
{
	if (caret_ > text_.size()) caret_ = text_.size();
	while (caret_ > 0 && caret_ < text_.size() && utf8::IsContinuation(static_cast<unsigned char>(text_[caret_])))
		--caret_;
}

void SingleLineInput::Clear()
{
	text_.clear();
	caret_ = 0;
	scrollX_ = 0;
}

void SingleLineInput::SetText(std::string text, bool caretToEnd)
{
	text_ = std::move(text);
	if (caretToEnd) caret_ = text_.size();
	ClampCaret();
	scrollX_ = 0;
}

std::string SingleLineInput::FilterSingleLine(std::string_view text)
{
	std::string filtered;
	filtered.reserve(text.size());
	for (std::size_t i = 0; i < text.size(); ++i)
	{
		const unsigned char c = static_cast<unsigned char>(text[i]);
		// \n \r \t とそれ以外の制御文字は単一行入力では使わない。
		if (c < 0x20) continue;
		if (c == 0x7f) continue;
		filtered += text[i];
	}
	return filtered;
}

bool SingleLineInput::Insert(std::string_view text)
{
	const std::string filtered = FilterSingleLine(text);
	if (filtered.empty()) return false;
	ClampCaret();
	text_.insert(caret_, filtered);
	caret_ += filtered.size();
	return true;
}

bool SingleLineInput::Replace(std::size_t begin, std::size_t end, std::string_view replacement)
{
	if (begin > end) std::swap(begin, end);
	begin = std::min(begin, text_.size());
	end = std::min(end, text_.size());
	const std::string filtered = FilterSingleLine(replacement);
	if (begin == end && filtered.empty()) return false;
	text_.replace(begin, end - begin, filtered);
	caret_ = begin + filtered.size();
	ClampCaret();
	return true;
}

void SingleLineInput::DeleteRange(std::size_t begin, std::size_t end)
{
	if (begin > end) std::swap(begin, end);
	begin = std::min(begin, text_.size());
	end = std::min(end, text_.size());
	if (begin == end) return;
	text_.erase(begin, end - begin);
	caret_ = begin;
	ClampCaret();
}

bool SingleLineInput::DeleteBackward()
{
	ClampCaret();
	if (caret_ == 0) return false;
	const auto begin = utf8::PrevBoundary(text_, caret_);
	DeleteRange(begin, caret_);
	return true;
}

bool SingleLineInput::DeleteForward()
{
	ClampCaret();
	if (caret_ >= text_.size()) return false;
	const auto end = utf8::NextBoundary(text_, caret_);
	DeleteRange(caret_, end);
	return true;
}

void SingleLineInput::MoveLeft()
{
	ClampCaret();
	caret_ = utf8::PrevBoundary(text_, caret_);
}

void SingleLineInput::MoveRight()
{
	ClampCaret();
	caret_ = utf8::NextBoundary(text_, caret_);
}

void SingleLineInput::MoveHome() { caret_ = 0; }
void SingleLineInput::MoveEnd() { caret_ = text_.size(); }

void SingleLineInput::SetCaret(std::size_t caret)
{
	caret_ = std::min(caret, text_.size());
	ClampCaret();
}

void SingleLineInput::MoveCaretToLocalX(int localX, SDL3::TTF::Font *font)
{
	const int target = std::max(0, localX + ui::ToDelta(scrollX_));
	caret_ =
		utf8::NearestBoundaryByWidth(text_, 0, target, [&](std::string_view text) { return TextWidth(font, text); });
	ClampCaret();
}

void SingleLineInput::HandleClickLocalX(int localX, SDL3::TTF::Font *font, int available, int margin)
{
	MoveCaretToLocalX(localX, font);
	EnsureCaretVisible(font, available, margin);
}

int SingleLineInput::CaretX(SDL3::TTF::Font *font) const
{
	const std::size_t caret = std::min(caret_, text_.size());
	return TextWidth(font, std::string_view(text_).substr(0, caret)) - ui::ToDelta(scrollX_);
}

bool SingleLineInput::PasteFromClipboard()
{
	const auto text = SDL3::SDL::Clipboard::GetText();
	if (text.empty()) return false;
	return Insert(text);
}

SingleLineInput::EditResult SingleLineInput::HandleEvent(const SDL_Event &event, bool allowTabToConsume)
{
	EditResult result;
	switch (event.type)
	{
	case SDL_EVENT_TEXT_INPUT:
		result.handled = true;
		result.textChanged = Insert(event.text.text ? event.text.text : "");
		return result;
	case SDL_EVENT_KEY_DOWN: {
		const bool ctrl = (event.key.mod & SDL_KMOD_CTRL) != 0;
		switch (event.key.key)
		{
		case SDLK_BACKSPACE:
			result.handled = true;
			result.textChanged = DeleteBackward();
			return result;
		case SDLK_DELETE:
			result.handled = true;
			result.textChanged = DeleteForward();
			return result;
		case SDLK_LEFT:
			MoveLeft();
			result.handled = true;
			return result;
		case SDLK_RIGHT:
			MoveRight();
			result.handled = true;
			return result;
		case SDLK_HOME:
			MoveHome();
			result.handled = true;
			return result;
		case SDLK_END:
			MoveEnd();
			result.handled = true;
			return result;
		case SDLK_V:
			if (ctrl)
			{
				result.handled = true;
				result.textChanged = PasteFromClipboard();
			}
			return result;
		case SDLK_TAB:
			if (allowTabToConsume) result.handled = true;
			return result;
		default: return result;
		}
	}
	default: return result;
	}
}

void SingleLineInput::EnsureCaretVisible(SDL3::TTF::Font *font, int available, int margin)
{
	available = std::max(0, available);
	const int caretX = TextWidth(font, std::string_view(text_).substr(0, std::min(caret_, text_.size())));
	margin = std::min(std::max(0, margin), available / 4);
	const int minScroll = std::max(0, caretX - available + margin);
	const int maxScroll = std::max(0, caretX - margin);
	const int current = ui::ToDelta(scrollX_);
	const int next = std::clamp(current, minScroll, maxScroll);
	scrollX_ = ui::ToCount(std::clamp(next, 0, TextWidth(font, text_)));
}
