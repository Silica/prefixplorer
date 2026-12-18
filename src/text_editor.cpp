#include "text_editor.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <utility>

#include "path_util.h"
#include "settings.h"
#include "text_encoding.h"
#include "theme.h"
#include "utf8.h"

namespace
{
std::string PreferredNewlineForPath(const std::filesystem::path &path)
{
	auto ext = ToUtf8(path.extension());
	for (char &c : ext)
	{
		if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
	}
	if (ext == ".bat" || ext == ".cmd") return "\r\n";
	return "\n";
}

std::string DetectNewline(std::string_view content, std::string_view defaultNewline)
{
	bool sawCrlf = false;
	bool sawLf = false;
	bool sawCr = false;
	for (std::size_t i = 0; i < content.size(); ++i)
	{
		const char c = content[i];
		if (c == '\r')
		{
			if (i + 1 < content.size() && content[i + 1] == '\n')
			{
				sawCrlf = true;
				++i;
			}
			else sawCr = true;
		}
		else if (c == '\n') sawLf = true;
	}
	if (sawCrlf) return "\r\n";
	if (sawLf || sawCr) return "\n";
	return std::string(defaultNewline);
}

std::vector<std::string> SplitContent(std::string_view content, std::string &newline, std::string_view defaultNewline,
									  bool &replacedControl)
{
	newline = DetectNewline(content, defaultNewline);
	std::vector<std::string> lines;
	std::string line;
	for (std::size_t i = 0; i < content.size(); ++i)
	{
		const char c = content[i];
		if (c == '\r' || c == '\n')
		{
			lines.push_back(line);
			line.clear();
			if (c == '\r' && i + 1 < content.size() && content[i + 1] == '\n') ++i;
			continue;
		}
		if (c != '\t' && static_cast<unsigned char>(c) < 0x20)
		{
			line += '?';
			replacedControl = true;
		}
		else line += c;
	}
	lines.push_back(line);
	return lines;
}

std::string JoinContent(const std::vector<std::string> &lines, std::string_view newline)
{
	std::string content;
	for (std::size_t i = 0; i < lines.size(); ++i)
	{
		if (i > 0) content += newline;
		content += lines[i];
	}
	return content;
}
} // namespace

std::size_t TextEditor::TabWidth() { return config::Current().tabWidth; }

bool TextEditor::IsWord(char c)
{
	const auto byte = static_cast<unsigned char>(c);
	return byte >= 0x80 || std::isalnum(byte) != 0 || c == '_';
}

std::string TextEditor::DisplayLine(std::string_view line)
{
	std::string result;
	result.reserve(line.size());
	for (char c : line)
	{
		if (c == '\t') result.append(TabWidth(), ' ');
		else result += c;
	}
	return result;
}

std::size_t TextEditor::DisplayOffset(std::string_view line, std::size_t byteOffset)
{
	std::size_t display = 0;
	for (std::size_t i = 0; i < line.size() && i < byteOffset; ++i) display += line[i] == '\t' ? TabWidth() : 1;
	return display;
}

std::size_t TextEditor::SourceOffset(std::string_view line, std::size_t displayOffset)
{
	std::size_t source = 0;
	std::size_t display = 0;
	while (source < line.size() && display < displayOffset)
	{
		const std::size_t step = line[source] == '\t' ? TabWidth() : 1;
		if (display + step > displayOffset) break; // 展開されたタブの途中ならタブの位置とみなす
		display += step;
		++source;
	}
	return source;
}

std::size_t TextEditor::ClampColumn(std::size_t line, std::size_t column) const
{
	const auto &text = lines_[line];
	column = std::min(column, text.size());
	while (column > 0 && column < text.size() && utf8::IsContinuation(static_cast<unsigned char>(text[column])))
		--column;
	return column;
}

TextEditor::Position TextEditor::ClampPosition(Position p) const
{
	p.line = std::min(p.line, lines_.size() - 1);
	p.column = ClampColumn(p.line, p.column);
	return p;
}

std::string TextEditor::TextBetween(Position start, Position end) const
{
	start = ClampPosition(start);
	end = ClampPosition(end);
	if (Before(end, start)) std::swap(start, end);
	if (start == end) return {};

	if (start.line == end.line) return lines_[start.line].substr(start.column, end.column - start.column);

	std::string result = lines_[start.line].substr(start.column);
	for (std::size_t i = start.line + 1; i < end.line; ++i)
	{
		result += '\n';
		result += lines_[i];
	}
	result += '\n';
	result += lines_[end.line].substr(0, end.column);
	return result;
}

std::vector<std::string> TextEditor::SplitLines(std::string_view text)
{
	std::vector<std::string> parts;
	std::size_t begin = 0;
	for (std::size_t i = 0; i < text.size(); ++i)
	{
		if (text[i] != '\n') continue;
		parts.emplace_back(text.substr(begin, i - begin));
		begin = i + 1;
	}
	parts.emplace_back(text.substr(begin));
	return parts;
}

std::string TextEditor::NormalizeInput(std::string_view input)
{
	std::string text;
	text.reserve(input.size());
	for (std::size_t i = 0; i < input.size(); ++i)
	{
		const auto byte = static_cast<unsigned char>(input[i]);
		if (byte < 0x20 && input[i] != '\r' && input[i] != '\n' && input[i] != '\t') continue;
		if (input[i] == '\r')
		{
			text += '\n';
			if (i + 1 < input.size() && input[i + 1] == '\n') ++i;
			continue;
		}
		text += input[i];
	}
	return text;
}

TextEditor::Position TextEditor::EndAfter(Position start, std::string_view text)
{
	if (text.empty()) return start;
	const auto last = text.find_last_of('\n');
	if (last == std::string_view::npos)
	{
		start.column += text.size();
		return start;
	}
	start.line += ui::ToCount(std::count(text.begin(), text.end(), '\n'));
	start.column = text.size() - last - 1;
	return start;
}

void TextEditor::ApplyRange(Position start, Position end, std::string_view replacement)
{
	start = ClampPosition(start);
	end = ClampPosition(end);
	if (Before(end, start)) std::swap(start, end);

	if (start.line == end.line) lines_[start.line].erase(start.column, end.column - start.column);
	else
	{
		std::string tail = lines_[end.line].substr(end.column);
		lines_[start.line].erase(start.column);
		lines_.erase(lines_.begin() + static_cast<std::ptrdiff_t>(start.line + 1),
					 lines_.begin() + static_cast<std::ptrdiff_t>(end.line + 1));
		lines_[start.line] += tail;
	}

	if (replacement.empty()) return;
	const auto parts = SplitLines(replacement);
	if (parts.size() == 1)
	{
		lines_[start.line].insert(start.column, parts.front());
		return;
	}

	std::string tail = lines_[start.line].substr(start.column);
	lines_[start.line].erase(start.column);
	lines_[start.line] += parts.front();
	for (std::size_t i = 1; i + 1 < parts.size(); ++i)
		lines_.insert(lines_.begin() + static_cast<std::ptrdiff_t>(start.line + i), parts[i]);
	std::string last = parts.back() + tail;
	lines_.insert(lines_.begin() + static_cast<std::ptrdiff_t>(start.line + parts.size() - 1), std::move(last));
}

void TextEditor::RestoreState(const EditState &state)
{
	cursor_ = state.cursor;
	anchor_ = state.anchor;
	desiredColumn_ = state.desiredColumn;
	newline_ = state.newline;
	currentRevision_ = state.revision;
	error_.clear();
}

void TextEditor::TrimHistory(std::vector<TextDelta> &history) const
{
	std::size_t bytes = 0;
	for (const auto &delta : history) bytes += delta.ByteCost();
	const auto &cfg = config::Current();
	while (!history.empty() && (history.size() > cfg.undoLimit || (bytes > cfg.undoByteLimit && history.size() > 1)))
	{
		bytes -= history.front().ByteCost();
		history.erase(history.begin());
	}
}

void TextEditor::PushUndo(TextDelta delta)
{
	undoStack_.push_back(std::move(delta));
	TrimHistory(undoStack_);
	redoStack_.clear();
}

void TextEditor::CommitEdit(Position start, Position end, std::string_view replacement, Position cursorAfter,
							Position anchorAfter, std::size_t desiredAfter)
{
	if (!loaded_)
	{
		error_ = "読み込めていないファイルは編集できません";
		return;
	}
	start = ClampPosition(start);
	end = ClampPosition(end);
	if (Before(end, start)) std::swap(start, end);

	const EditState before = CaptureState();
	std::string inserted(replacement);
	std::string removed = TextBetween(start, end);
	ApplyRange(start, end, inserted);

	cursor_ = ClampPosition(cursorAfter);
	anchor_ = ClampPosition(anchorAfter);
	desiredColumn_ = desiredAfter;
	currentRevision_ = nextRevision_++;

	TextDelta delta{start, std::move(removed), std::move(inserted), before, CaptureState()};
	PushUndo(std::move(delta));
}

TextEditor::Metrics TextEditor::GetMetrics(const SDL3::Rect &area, SDL3::TTF::Font *font) const
{
	const auto &cfg = config::Current();
	const int lineHeight = config::LineHeight(font, cfg.lineGap, cfg.minLineHeight, cfg.fallbackLineHeight);
	const int padding = cfg.padding;
	const int statusHeight = lineHeight + cfg.statusPadding;
	const int findHeight = finding_ ? lineHeight + cfg.statusPadding : 0;
	const auto rows = ui::CountRows(area.rect.h - padding * 2 - statusHeight - findHeight, lineHeight);
	return {lineHeight, padding, statusHeight, findHeight, rows, area.rect.x + padding};
}

void TextEditor::EnsureHorizontalVisible(int caretX, int available)
{
	available = std::max(0, available);
	const int margin = std::min(available / caretMarginDivisor, caretMarginMax);
	if (caretX < horizontal_ + margin) horizontal_ = std::max(0, caretX - margin);
	else if (caretX > horizontal_ + available - margin) horizontal_ = std::max(0, caretX - available + margin);
}

void TextEditor::ScrollBy(ui::Delta delta, ui::Count rows)
{ scroll_ = ui::Shift(scroll_, delta, ui::MaxScroll(lines_.size(), rows)); }

void TextEditor::ScrollHorizontalBy(ui::Delta delta, const Metrics &metrics, const SDL3::Rect &area,
									SDL3::TTF::Font *font)
{
	if (delta == 0) return;
	const int maxScroll = MaxHorizontalScroll(metrics, area, font);
	horizontal_ = ui::ToDelta(ui::Shift(ui::ToCount(horizontal_), delta, ui::ToCount(maxScroll)));
}

SDL3::Rect TextEditor::ContentArea(const SDL3::Rect &area, SDL3::TTF::Font *font) const
{
	const auto metrics = GetMetrics(area, font);
	return {area.rect.x, area.rect.y, area.rect.w,
			std::max(0, area.rect.h - metrics.statusHeight - metrics.findHeight)};
}

int TextEditor::MaxHorizontalScroll(const Metrics &metrics, const SDL3::Rect &area, SDL3::TTF::Font *font) const
{
	// 表示中の行の幅だけを調べる。全行を毎回測ると大きなファイルで重くなる。
	int widest = 0;
	const auto last = std::min(lines_.size(), scroll_ + metrics.rows);
	for (ui::Index i = scroll_; i < last; ++i) widest = std::max(widest, TextWidth(font, DisplayLine(lines_[i])));
	const int available = std::max(0, area.rect.w - metrics.padding * 2);
	return std::max(0, widest - available);
}

ScrollBar::Layout TextEditor::VScrollLayout(const SDL3::Rect &area, SDL3::TTF::Font *font) const
{
	const auto metrics = GetMetrics(area, font);
	return ScrollBar::Vertical(ContentArea(area, font), lines_.size(), metrics.rows, scroll_);
}

ScrollBar::Layout TextEditor::HScrollLayout(const SDL3::Rect &area, SDL3::TTF::Font *font) const
{
	const auto metrics = GetMetrics(area, font);
	const int available = std::max(0, area.rect.w - metrics.padding * 2);
	const int total = MaxHorizontalScroll(metrics, area, font) + available;
	return ScrollBar::Horizontal(ContentArea(area, font), total, available, horizontal_);
}

bool TextEditor::HandleScrollBarEvent(const SDL_Event &event, const SDL3::Rect &area, SDL3::TTF::Font *font,
									  EventResult &result)
{
	const auto v = VScrollLayout(area, font);
	const auto h = HScrollLayout(area, font);
	const auto metrics = GetMetrics(area, font);
	switch (event.type)
	{
	case SDL_EVENT_MOUSE_BUTTON_DOWN: {
		if (event.button.button != SDL_BUTTON_LEFT) return false;
		const auto point = ui::ToPoint(event.button.x, event.button.y);
		if (v.visible && v.track.PointInRect(point))
		{
			draggingVScroll_ = true;
			if (const auto scroll = ScrollBar::ScrollFromClickY(v, point.point.y)) scroll_ = *scroll;
			result.handled = true;
			return true;
		}
		if (h.visible && h.track.PointInRect(point))
		{
			draggingHScroll_ = true;
			if (const auto scroll = ScrollBar::ScrollFromClickX(h, point.point.x)) horizontal_ = *scroll;
			result.handled = true;
			return true;
		}
		return false;
	}
	case SDL_EVENT_MOUSE_MOTION:
		if (draggingVScroll_)
		{
			if (const auto scroll = ScrollBar::ScrollFromClickY(v, ui::ToPixel(event.motion.y))) scroll_ = *scroll;
			result.handled = true;
			return true;
		}
		if (draggingHScroll_)
		{
			if (const auto scroll = ScrollBar::ScrollFromClickX(h, ui::ToPixel(event.motion.x))) horizontal_ = *scroll;
			result.handled = true;
			return true;
		}
		return false;
	case SDL_EVENT_MOUSE_BUTTON_UP:
		if (event.button.button != SDL_BUTTON_LEFT) return false;
		if (draggingVScroll_ || draggingHScroll_)
		{
			draggingVScroll_ = false;
			draggingHScroll_ = false;
			result.handled = true;
			return true;
		}
		return false;
	default: (void)metrics; return false;
	}
}

void TextEditor::SetColumn(std::size_t column, bool extend)
{
	cursor_.column = ClampColumn(cursor_.line, column);
	desiredColumn_ = cursor_.column;
	if (!extend) anchor_ = cursor_;
}

void TextEditor::MoveHorizontal(int direction, bool extend)
{
	if (direction < 0)
	{
		if (cursor_.column > 0) SetColumn(utf8::PrevBoundary(lines_[cursor_.line], cursor_.column), extend);
		else if (cursor_.line > 0)
		{
			--cursor_.line;
			SetColumn(lines_[cursor_.line].size(), extend);
		}
	}
	else if (cursor_.column < lines_[cursor_.line].size())
		SetColumn(utf8::NextBoundary(lines_[cursor_.line], cursor_.column), extend);
	else if (cursor_.line + 1 < lines_.size())
	{
		++cursor_.line;
		SetColumn(0, extend);
	}
}

void TextEditor::MoveWord(int direction, bool extend)
{
	const auto &text = lines_[cursor_.line];
	std::size_t pos = cursor_.column;
	if (direction < 0)
	{
		while (pos > 0 && !IsWord(text[pos - 1])) --pos;
		while (pos > 0 && IsWord(text[pos - 1])) --pos;
	}
	else
	{
		while (pos < text.size() && !IsWord(text[pos])) ++pos;
		while (pos < text.size() && IsWord(text[pos])) ++pos;
	}
	SetColumn(pos, extend);
}

void TextEditor::MoveVertical(ui::Delta delta, bool extend)
{
	cursor_.line = ui::Shift(cursor_.line, delta, lines_.size() - 1);
	cursor_.column = ClampColumn(cursor_.line, desiredColumn_);
	if (!extend) anchor_ = cursor_;
}

void TextEditor::SelectAll()
{
	anchor_ = {0, 0};
	cursor_ = {lines_.size() - 1, lines_.back().size()};
	desiredColumn_ = cursor_.column;
}

void TextEditor::SelectWord(Position at)
{
	const auto &text = lines_[at.line];
	std::size_t start = at.column;
	while (start > 0 && IsWord(text[start - 1])) --start;
	std::size_t end = at.column;
	while (end < text.size() && IsWord(text[end])) ++end;
	if (start == end)
	{
		// 単語ではない位置をダブルクリックした場合は1文字を選択する。
		if (end < text.size()) end = utf8::NextBoundary(text, end);
		else if (start > 0) start = utf8::PrevBoundary(text, start);
	}
	anchor_ = {at.line, start};
	cursor_ = {at.line, end};
	desiredColumn_ = cursor_.column;
}

void TextEditor::SelectLine(std::size_t line)
{
	anchor_ = {line, 0};
	cursor_ = {line, lines_[line].size()};
	desiredColumn_ = cursor_.column;
}

std::string TextEditor::SelectionText() const
{
	if (!HasSelection()) return {};
	return TextBetween(SelectionStart(), SelectionEnd());
}

std::string TextEditor::FoldCase(std::string_view text)
{
	std::string result(text);
	for (char &c : result) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return result;
}

bool TextEditor::Find(bool forward, Position from)
{
	if (findInput_.Text().empty()) return false;
	const std::string needle = FoldCase(findInput_.Text());
	const ui::Count count = lines_.size();
	from = ClampPosition(from);

	const auto searchLine = [&](ui::Index line, std::size_t start) {
		const std::string haystack = FoldCase(lines_[line]);
		if (forward) return haystack.find(needle, start);
		if (start == 0) return std::string::npos;
		return haystack.rfind(needle, start - 1);
	};
	const auto select = [&](ui::Index line, std::size_t found) {
		anchor_ = {line, found};
		cursor_ = {line, found + needle.size()};
		desiredColumn_ = cursor_.column;
		return true;
	};

	for (ui::Count step = 0; step < count; ++step)
	{
		const auto line = forward ? (from.line + step) % count : (from.line + count - step) % count;
		const auto start = step != 0 ? (forward ? ui::Index{0} : lines_[line].size()) : from.column;
		if (const auto found = searchLine(line, start); found != std::string::npos) return select(line, found);
	}
	// 折り返し: 開始行の残り（前方なら先頭側、後方なら末尾側）を探す。
	if (const auto found = searchLine(from.line, forward ? 0 : lines_[from.line].size()); found != std::string::npos)
		return select(from.line, found);
	return false;
}

void TextEditor::SearchFromOrigin() { findMissed_ = !Find(true, findOrigin_); }

void TextEditor::RepeatFind(bool forward)
{
	if (findInput_.Text().empty()) return;
	findMissed_ = !Find(forward, forward ? SelectionEnd() : SelectionStart());
}

void TextEditor::CloseFind()
{
	finding_ = false;
	findMissed_ = false;
}

void TextEditor::DeleteCurrentSelection()
{
	if (!HasSelection()) return;
	const Position start = SelectionStart();
	const Position end = SelectionEnd();
	CommitEdit(start, end, "", start, start, start.column);
}

void TextEditor::InsertText(std::string_view input)
{
	const std::string inserted = NormalizeInput(input);
	if (inserted.empty()) return;

	const Position start = HasSelection() ? SelectionStart() : cursor_;
	const Position end = HasSelection() ? SelectionEnd() : cursor_;
	const Position after = EndAfter(ClampPosition(start), inserted);
	CommitEdit(start, end, inserted, after, after, after.column);
}

void TextEditor::DeleteBackward()
{
	if (HasSelection())
	{
		DeleteCurrentSelection();
		return;
	}
	Position start;
	Position end;
	if (cursor_.column > 0)
	{
		start = {cursor_.line, utf8::PrevBoundary(lines_[cursor_.line], cursor_.column)};
		end = cursor_;
	}
	else if (cursor_.line > 0)
	{
		start = {cursor_.line - 1, lines_[cursor_.line - 1].size()};
		end = {cursor_.line, 0};
	}
	else return;
	CommitEdit(start, end, "", start, start, start.column);
}

void TextEditor::DeleteForward()
{
	if (HasSelection())
	{
		DeleteCurrentSelection();
		return;
	}
	Position start;
	Position end;
	if (cursor_.column < lines_[cursor_.line].size())
	{
		start = cursor_;
		end = {cursor_.line, utf8::NextBoundary(lines_[cursor_.line], cursor_.column)};
	}
	else if (cursor_.line + 1 < lines_.size())
	{
		start = {cursor_.line, lines_[cursor_.line].size()};
		end = {cursor_.line + 1, 0};
	}
	else return;
	CommitEdit(start, end, "", start, start, start.column);
}

void TextEditor::RemoveIndent()
{
	std::size_t count = 0;
	const auto &line = lines_[cursor_.line];
	while (count < line.size() && count < TabWidth() && line[count] == ' ') ++count;
	if (count == 0) return;
	const std::size_t column = cursor_.column > count ? cursor_.column - count : 0;
	const Position after{cursor_.line, column};
	CommitEdit({cursor_.line, 0}, {cursor_.line, count}, "", after, after, column);
}

bool TextEditor::MoveCaretToPoint(const SDL3::Point &point, const SDL3::Rect &area, SDL3::TTF::Font *font, bool extend)
{
	const auto metrics = GetMetrics(area, font);
	const int localY = point.point.y - area.rect.y - metrics.padding;
	if (localY < 0) return false;
	const auto row = scroll_ + ui::CountRows(localY, metrics.lineHeight);
	if (row >= lines_.size()) return false;

	const auto display = DisplayLine(lines_[row]);
	const std::string_view view(display);
	const int target = point.point.x - area.rect.x - metrics.padding + horizontal_;
	const auto widthOf = [&](std::string_view part) { return TextWidth(font, part); };
	const std::size_t best = utf8::NearestBoundaryByWidth(view, 0, target, widthOf);

	cursor_.line = row;
	SetColumn(SourceOffset(lines_[row], best), extend);
	return true;
}

void TextEditor::OpenFind()
{
	finding_ = true;
	findMissed_ = false;
	const auto selected = SelectionText();
	// 選択があればそれを検索語にする。選択がないときは前回の検索語を残して続きから探せるようにする。
	if (!selected.empty() && selected.find('\n') == std::string::npos) findInput_.SetText(selected, true);
	findOrigin_ = HasSelection() ? SelectionStart() : cursor_;
	if (!findInput_.Text().empty()) SearchFromOrigin();
}

bool TextEditor::PerformAction(Action action)
{
	if (!loaded_) return false;
	switch (action)
	{
	case Action::Save: Save(); return true;
	case Action::Undo: Undo(); return true;
	case Action::Redo: Redo(); return true;
	case Action::Cut: Cut(); return true;
	case Action::Copy: Copy(); return true;
	case Action::Paste: Paste(); return true;
	case Action::SelectAll: SelectAllText(); return true;
	case Action::Find: OpenFind(); return true;
	default: return false;
	}
}

void TextEditor::UpdateLayout(const SDL3::Rect &area, SDL3::TTF::Font *font)
{
	if (area.rect.w <= 0 || area.rect.h <= 0) return;
	const auto metrics = GetMetrics(area, font);
	if (cursorRevealed_ && cursor_ == revealedCursor_)
	{
		// キャレットが動いていないときは、ホイール / タッチによるスクロールを
		// 尊重して画面をキャレットへ引き戻さない。内容や領域の変化で範囲外に
		// なった分だけ丸める。
		if (metrics.rows > 0) scroll_ = ui::ClampScroll(scroll_, lines_.size(), metrics.rows);
		return;
	}
	scroll_ = ui::EnsureVisible(scroll_, cursor_.line, lines_.size(), metrics.rows);

	const auto currentDisplay = DisplayLine(lines_[cursor_.line]);
	const std::string_view currentView(currentDisplay);
	const auto widthTo = [&](std::size_t offset) { return TextWidth(font, currentView.substr(0, offset)); };
	const std::size_t caretDisplay = DisplayOffset(lines_[cursor_.line], cursor_.column);
	const int available = std::max(0, area.rect.w - metrics.padding * 2);
	EnsureHorizontalVisible(widthTo(caretDisplay), available);

	revealedCursor_ = cursor_;
	cursorRevealed_ = true;
}

bool TextEditor::Open(const std::filesystem::path &path, TextEncoding encoding, bool allowNew)
{
	// 読み込みに失敗したときに path_ だけが元ファイルを指したままになると、
	// 空の内容で保存して元ファイルを破壊する。まずローカルに読み切ってから、
	// 成功した場合だけエディタの状態を置き換える。
	std::error_code existsEc;
	const bool exists = fs::exists(path, existsEc);
	if (existsEc)
	{
		error_ = "ファイルを確認できません";
		return false;
	}
	if (exists)
	{
		std::error_code dirEc;
		if (fs::is_directory(path, dirEc))
		{
			error_ = "ディレクトリは開けません";
			return false;
		}
	}

	const auto limit = config::Current().editorMaxFileBytes;
	std::error_code sizeEc;
	const auto fileSize = fs::file_size(path, sizeEc);
	if (exists && !sizeEc && fileSize > limit)
	{
		error_ = "ファイルが大きすぎます (上限 " + FormatSize(limit) + ")";
		return false;
	}

	if (!exists)
	{
		if (!allowNew)
		{
			error_ = "ファイルを開けません";
			return false;
		}
		std::error_code parentEc;
		const auto parent = path.parent_path();
		const bool parentOk = parent.empty() || (fs::exists(parent, parentEc) && fs::is_directory(parent, parentEc));
		if (!parentOk)
		{
			error_ = "親ディレクトリが見つかりません";
			return false;
		}

		const auto defaultNewline = PreferredNewlineForPath(path);
		path_ = path;
		lines_ = {std::string{}};
		newline_ = defaultNewline;
		encoding_ = encoding;
		utf8Bom_ = false;
		needsEncodingConfirmation_ = false;
		error_.clear();
		warning_.clear();
		scroll_ = 0;
		horizontal_ = 0;
		cursor_ = {};
		anchor_ = {};
		desiredColumn_ = 0;
		cursorRevealed_ = false;
		savedRevision_ = nextRevision_++;
		currentRevision_ = nextRevision_++;
		loaded_ = true;
		dragging_ = false;
		finding_ = false;
		findInput_.Clear();
		findOrigin_ = {};
		findMissed_ = false;
		undoStack_.clear();
		redoStack_.clear();
		return true;
	}

	std::ifstream file(path, std::ios::binary);
	if (!file)
	{
		error_ = "ファイルを開けません";
		return false;
	}

	// サイズ取得に失敗した場合や、確認後にファイルが大きくなった場合に備えて
	// 読み込み量自体も上限で打ち切る。
	std::string content;
	if (!sizeEc) content.reserve(static_cast<std::size_t>(std::min<std::uintmax_t>(fileSize, limit)));
	char buffer[64 * 1024];
	while (file)
	{
		file.read(buffer, static_cast<std::streamsize>(sizeof(buffer)));
		const auto read = file.gcount();
		if (read <= 0) break;
		const auto amount = static_cast<std::size_t>(read);
		if (content.size() + amount > limit)
		{
			error_ = "ファイルが大きすぎます (上限 " + FormatSize(limit) + ")";
			return false;
		}
		content.append(buffer, amount);
	}
	if (file.bad())
	{
		error_ = "ファイルを読み込めません";
		return false;
	}

	auto decoded = text_encoding::DecodeText(content, encoding);
	if (!decoded.ok)
	{
		error_ = decoded.error;
		return false;
	}
	if (decoded.utf8.find('\0') != std::string::npos)
	{
		error_ = "バイナリファイルは表示できません";
		return false;
	}

	const auto defaultNewline = PreferredNewlineForPath(path);
	std::string newline;
	bool replacedControl = false;
	auto lines = SplitContent(decoded.utf8, newline, defaultNewline, replacedControl);
	// 読み込んだ内容をそのまま保存し直したときに元のバイト列と一致するか。
	// 改行の正規化・制御文字の置換・CP932 の重複マッピングをまとめて検出する。
	const auto normalized = text_encoding::EncodeText(JoinContent(lines, newline), encoding, decoded.utf8Bom, false);
	const bool changed = !normalized.ok || normalized.bytes != content;

	path_ = path;
	lines_ = std::move(lines);
	newline_ = std::move(newline);
	encoding_ = encoding;
	utf8Bom_ = decoded.utf8Bom;
	needsEncodingConfirmation_ = false;
	error_.clear();
	warning_.clear();
	scroll_ = 0;
	horizontal_ = 0;
	cursor_ = {};
	anchor_ = {};
	desiredColumn_ = 0;
	cursorRevealed_ = false;
	savedRevision_ = nextRevision_++;
	currentRevision_ = changed ? nextRevision_++ : savedRevision_;
	loaded_ = true;
	dragging_ = false;
	finding_ = false;
	findInput_.Clear();
	findOrigin_ = {};
	findMissed_ = false;
	undoStack_.clear();
	redoStack_.clear();
	if (changed)
		warning_ = replacedControl ? "制御文字を '?' に置換しました。保存すると元のファイルと異なります"
								   : "読み込み時に変換しました。保存すると元のファイルと異なります";
	return true;
}

bool TextEditor::WriteContent(bool replaceUnencodable)
{
	needsEncodingConfirmation_ = false;
	if (!loaded_)
	{
		error_ = "読み込めていないファイルは保存できません";
		return false;
	}
	if (path_.empty())
	{
		error_ = "保存先がありません";
		return false;
	}

	// 変換後のバイト列を先に完成させる。変換に失敗した状態で
	// 元ファイルを切り詰めない。
	auto encoded = text_encoding::EncodeText(JoinContent(lines_, newline_), encoding_, utf8Bom_, replaceUnencodable);
	if (!encoded.ok)
	{
		needsEncodingConfirmation_ = encoded.lossy;
		error_ = encoded.error;
		return false;
	}

	// 元ファイルを直接上書きする。一時ファイル + rename で置き換えると
	// inode・所有者・ACL・拡張属性・ハードリンクが失われるため、
	// メタデータを維持することを優先する。
	// 書き込み途中で失敗した場合、元の内容は保証されない。
	std::ofstream file(path_, std::ios::binary | std::ios::trunc);
	if (!file)
	{
		error_ = "ファイルを保存できません";
		return false;
	}
	file.write(encoded.bytes.data(), static_cast<std::streamsize>(encoded.bytes.size()));
	file.close();
	if (!file)
	{
		error_ = "ファイルに書き込めません";
		return false;
	}

	if (encoded.lossy)
	{
		// ディスクに書いた内容へバッファを合わせる。保存後にバッファだけ元の
		// 文字が残っていると、変更ありの意味が壊れる。
		auto decoded = text_encoding::DecodeText(encoded.bytes, encoding_);
		if (decoded.ok)
		{
			std::string newline;
			bool replacedControl = false;
			lines_ = SplitContent(decoded.utf8, newline, PreferredNewlineForPath(path_), replacedControl);
			newline_ = std::move(newline);
			utf8Bom_ = decoded.utf8Bom;
			cursor_ = ClampPosition(cursor_);
			anchor_ = ClampPosition(anchor_);
			desiredColumn_ = cursor_.column;
		}
		undoStack_.clear();
		redoStack_.clear();
	}

	error_.clear();
	warning_.clear();
	savedRevision_ = currentRevision_;
	return true;
}

bool TextEditor::Save() { return WriteContent(false); }

bool TextEditor::SaveReplacingUnencodable() { return WriteContent(true); }

bool TextEditor::Undo()
{
	if (undoStack_.empty()) return false;
	TextDelta delta = std::move(undoStack_.back());
	undoStack_.pop_back();

	// 現在は inserted が入っているので、その範囲を removed に戻す。
	const Position end = EndAfter(delta.start, delta.inserted);
	ApplyRange(delta.start, end, delta.removed);
	RestoreState(delta.before);

	redoStack_.push_back(std::move(delta));
	TrimHistory(redoStack_);
	return true;
}

bool TextEditor::Redo()
{
	if (redoStack_.empty()) return false;
	TextDelta delta = std::move(redoStack_.back());
	redoStack_.pop_back();

	// 現在は removed が入っているので、その範囲を inserted に戻す。
	const Position end = EndAfter(delta.start, delta.removed);
	ApplyRange(delta.start, end, delta.inserted);
	RestoreState(delta.after);

	undoStack_.push_back(std::move(delta));
	TrimHistory(undoStack_);
	return true;
}

bool TextEditor::Copy()
{
	if (!HasSelection()) return false;
	return SDL3::SDL::Clipboard::SetText(SelectionText());
}

bool TextEditor::Cut()
{
	if (!HasSelection()) return false;
	if (!Copy()) return false;
	DeleteCurrentSelection();
	return true;
}

bool TextEditor::Paste()
{
	const auto text = SDL3::SDL::Clipboard::GetText();
	if (text.empty()) return false;
	InsertText(text);
	return true;
}

void TextEditor::Draw(SDL3::Renderer &renderer, SDL3::Rect area, SDL3::TTF::Font *textFont, TextRenderer &textRenderer,
					  bool focused)
{
	if (area.rect.w <= 0 || area.rect.h <= 0) return;
	const auto metrics = GetMetrics(area, textFont);

	renderer.SetDrawColor(Theme::BackGround);
	renderer.FillRect(area);

	const auto content = SDL3::Rect{area.rect.x, area.rect.y, area.rect.w,
									std::max(0, area.rect.h - metrics.statusHeight - metrics.findHeight)};
	{
		auto clip = renderer.EnterClip(content);
		const auto currentDisplay = DisplayLine(lines_[cursor_.line]);
		const std::string_view currentView(currentDisplay);
		const auto widthTo = [&](std::size_t offset) { return TextWidth(textFont, currentView.substr(0, offset)); };
		const std::size_t caretDisplay = DisplayOffset(lines_[cursor_.line], cursor_.column);
		const int shift = horizontal_;

		const auto selected = HasSelection();
		const auto start = SelectionStart();
		const auto end = SelectionEnd();
		const auto last = std::min(lines_.size(), scroll_ + metrics.rows);
		for (ui::Index i = scroll_; i < last; ++i)
		{
			const int y = area.rect.y + metrics.padding + ui::ToDelta(i - scroll_) * metrics.lineHeight;
			const auto display = DisplayLine(lines_[i]);
			const std::string_view view(display);
			if (selected && i >= start.line && i <= end.line)
			{
				const auto from = i == start.line ? DisplayOffset(lines_[i], start.column) : std::size_t{0};
				const auto to = i == end.line ? DisplayOffset(lines_[i], end.column) : display.size();
				const int x1 = metrics.textX + TextWidth(textFont, view.substr(0, from)) - shift;
				const int x2 = metrics.textX + TextWidth(textFont, view.substr(0, to)) - shift;
				if (x2 > x1)
				{
					renderer.SetDrawColor(Theme::FocusedTextBackGround);
					renderer.FillRect(SDL3::Rect{
						x1, y, x2 - x1, std::max(minHighlightHeight, metrics.lineHeight - minHighlightHeight)});
				}
			}
			textRenderer.Draw(renderer, textFont, display, {metrics.textX - shift, y}, Theme::Text);
		}

		// 検索中はキー入力が検索バーへ行くため、本文側のキャレットは出さない。
		if (focused && !finding_ && cursor_.line >= scroll_ && cursor_.line < last)
		{
			const int y = area.rect.y + metrics.padding + ui::ToDelta(cursor_.line - scroll_) * metrics.lineHeight;
			const int x = metrics.textX + widthTo(caretDisplay) - shift;
			renderer.SetDrawColor(Theme::FocusedText);
			renderer.FillRect(SDL3::Rect{x, y + caretInsetY, caretWidth,
										 std::max(minHighlightHeight, metrics.lineHeight - caretHeightReduction)});
		}
	}

	if (metrics.findHeight > 0)
	{
		const int barY = area.rect.y + area.rect.h - metrics.statusHeight - metrics.findHeight;
		const SDL3::Rect bar{area.rect.x, barY, area.rect.w, metrics.findHeight};
		renderer.SetDrawColor(Theme::FocusedTextBackGround);
		renderer.FillRect(bar);
		// 入力先が検索バーであることを枠線とキャレットで示す。
		renderer.SetDrawColor(focused ? Theme::FocusedText : Theme::DisabledText);
		renderer.Line({ui::ToFloat(bar.rect.x), ui::ToFloat(bar.rect.y) + ui::halfPixel},
					  {ui::ToFloat(bar.rect.x + bar.rect.w), ui::ToFloat(bar.rect.y) + ui::halfPixel});

		auto clip = renderer.EnterClip(bar);
		const std::string prefix = "検索中: ";
		const std::string missed = "  (見つかりません)";
		const std::string hint = "Enter:次  Shift+Enter:前  Esc:閉じる";
		const int textY = bar.rect.y + (metrics.findHeight - metrics.lineHeight) / 2;
		const int prefixWidth = TextWidth(textFont, prefix);
		const int findX = metrics.textX + prefixWidth;
		const int hintWidth = TextWidth(textFont, hint);
		const int hintX = bar.rect.x + bar.rect.w - metrics.padding - hintWidth;
		const int missedWidth = findMissed_ ? TextWidth(textFont, missed) : 0;
		// 入力領域の幅はヒント(と未ヒット時のメッセージ)を除いた残り。メッセージは
		// 入力テキストに追従せず入力領域の右横へ固定配置するため、ここでは幅計算にのみ使う。
		const int available =
			std::max(0, hintX - findX - metrics.padding - (findMissed_ ? missedWidth + metrics.padding : 0));
		findInput_.EnsureCaretVisible(textFont, available, 16);
		textRenderer.Draw(renderer, textFont, prefix, {metrics.textX, textY},
						  findMissed_ ? SDL3::Color::Red : Theme::Text);
		{
			// 入力テキストは検索欄の入力領域だけにクリップし、スクロール時に
			// プレフィックスへ被ったり、右側の表示に侵入したりしないようにする。
			auto inputClip = renderer.EnterClip(SDL3::Rect{findX, bar.rect.y, available, bar.rect.h});
			textRenderer.Draw(renderer, textFont, findInput_.Text(), {findX - ui::ToDelta(findInput_.ScrollX()), textY},
							  findMissed_ ? SDL3::Color::Red : Theme::Text);
			if (focused)
			{
				renderer.SetDrawColor(Theme::FocusedText);
				const int caretX = findX + findInput_.CaretX(textFont);
				renderer.FillRect(SDL3::Rect{caretX, textY + caretInsetY, caretWidth,
											 std::max(minHighlightHeight, metrics.lineHeight - caretHeightReduction)});
			}
		}
		// 「見つかりません」はスクロールする入力テキスト末尾ではなく、入力領域の右横に固定表示する。
		const int afterInputX = findX + available;
		if (findMissed_)
			textRenderer.Draw(renderer, textFont, missed, {afterInputX + metrics.padding, textY}, SDL3::Color::Red);
		const int rightEnd = afterInputX + (findMissed_ ? metrics.padding + missedWidth : 0);
		if (hintX >= rightEnd + metrics.padding)
			textRenderer.Draw(renderer, textFont, hint, {hintX, textY}, Theme::DisabledText);
	}

	const int statusY = area.rect.y + area.rect.h - metrics.statusHeight;
	renderer.SetDrawColor(Theme::FocusedTextBackGround);
	renderer.FillRect(SDL3::Rect{area.rect.x, statusY, area.rect.w, metrics.statusHeight});
	renderer.SetDrawColor(Theme::DisabledText);
	const float lineY = ui::ToFloat(statusY) + ui::halfPixel;
	renderer.Line({ui::ToFloat(area.rect.x), lineY}, {ui::ToFloat(area.rect.x + area.rect.w), lineY});

	const auto encodingLabel =
		encoding_.IsUtf8() ? (utf8Bom_ ? "UTF-8 BOM" : "UTF-8") : TextEncodingDisplayName(encoding_);
	const auto newlineLabel = (newline_ == "\r\n") ? "CRLF" : "LF";
	std::string status =
		std::string(encodingLabel) + "  " + newlineLabel + "  行 " + std::to_string(cursor_.line + 1) + ", 列 " +
		std::to_string(utf8::CharacterCount(std::string_view(lines_[cursor_.line]).substr(0, cursor_.column)) + 1) +
		" / " + std::to_string(lines_.size()) + "行";
	if (IsModified()) status += "  *変更あり";
	if (!warning_.empty()) status = warning_ + "  " + status;
	if (!error_.empty()) status = error_ + "  " + status;
	{
		auto clip = renderer.EnterClip(area);
		textRenderer.Draw(renderer, textFont, status, {metrics.textX, statusY + statusTextInsetY},
						  error_.empty() ? (!warning_.empty() ? SDL3::Color::Red : Theme::Text) : SDL3::Color::Red);
	}

	ScrollBar::Draw(renderer, VScrollLayout(area, textFont), draggingVScroll_);
	ScrollBar::Draw(renderer, HScrollLayout(area, textFont), draggingHScroll_);
}

TextEditor::EventResult TextEditor::HandleEvent(const SDL_Event &event, const SDL3::Rect &area,
												SDL3::TTF::Font *textFont)
{
	EventResult result;
	if (!loaded_) return result;
	if (HandleScrollBarEvent(event, area, textFont, result)) return result;
	const auto metrics = GetMetrics(area, textFont);
	switch (event.type)
	{
	case SDL_EVENT_TEXT_INPUT:
		if (finding_)
		{
			const auto edit = findInput_.HandleEvent(event);
			if (edit.textChanged) SearchFromOrigin();
		}
		else InsertText(event.text.text);
		result.handled = true;
		return result;
	case SDL_EVENT_KEY_DOWN: {
		const bool ctrl = (event.key.mod & SDL_KMOD_CTRL) != 0;
		const bool shift = (event.key.mod & SDL_KMOD_SHIFT) != 0;
		if (finding_)
		{
			switch (event.key.key)
			{
			case SDLK_ESCAPE:
				CloseFind();
				result.handled = true;
				return result;
			case SDLK_F3:
			case SDLK_RETURN:
			case SDLK_KP_ENTER:
				RepeatFind(!shift);
				result.handled = true;
				return result;
			default: break;
			}
			const auto edit = findInput_.HandleEvent(event);
			if (edit.textChanged)
			{
				if (findInput_.Text().empty()) findMissed_ = false;
				else SearchFromOrigin();
			}
			result.handled = true;
			return result;
		}
		// カーソル移動・文字編集はキーリピート、修飾キー、表示行数に依存するため
		// エディタ側で扱う。保存などのコマンドは input_map.h 経由で
		// PerformAction に届く。
		switch (event.key.key)
		{
		case SDLK_LEFT:
			if (ctrl) MoveWord(-1, shift);
			else MoveHorizontal(-1, shift);
			break;
		case SDLK_RIGHT:
			if (ctrl) MoveWord(1, shift);
			else MoveHorizontal(1, shift);
			break;
		case SDLK_UP: MoveVertical(-1, shift); break;
		case SDLK_DOWN: MoveVertical(1, shift); break;
		case SDLK_PAGEUP:
			MoveVertical(-ui::ToDelta(metrics.rows), shift);
			ScrollBy(-ui::ToDelta(metrics.rows), metrics.rows);
			break;
		case SDLK_PAGEDOWN:
			MoveVertical(ui::ToDelta(metrics.rows), shift);
			ScrollBy(ui::ToDelta(metrics.rows), metrics.rows);
			break;
		case SDLK_HOME:
			if (ctrl)
			{
				cursor_.line = 0;
				SetColumn(0, shift);
			}
			else SetColumn(0, shift);
			break;
		case SDLK_END:
			if (ctrl) cursor_.line = lines_.size() - 1;
			SetColumn(lines_[cursor_.line].size(), shift);
			break;
		case SDLK_BACKSPACE: DeleteBackward(); break;
		case SDLK_DELETE: DeleteForward(); break;
		case SDLK_RETURN:
		case SDLK_KP_ENTER: InsertText("\n"); break;
		case SDLK_TAB:
			if (shift) RemoveIndent();
			else InsertText(std::string(TabWidth(), ' '));
			break;
		case SDLK_ESCAPE: anchor_ = cursor_; break;
		default: return result;
		}
		result.handled = true;
		return result;
	}
	case SDL_EVENT_MOUSE_WHEEL: {
		if (!area.PointInRect(ui::ToPoint(event.wheel.mouse_x, event.wheel.mouse_y))) return result;
		ScrollBy(ui::WheelDelta(event), metrics.rows);
		// x / integer_x は横方向のスクロール。1列分を "0" の幅で近似する。
		const int columnWidth = std::max(1, TextWidth(textFont, "0"));
		ScrollHorizontalBy(ui::WheelDeltaX(event) * columnWidth, metrics, area, textFont);
		result.handled = true;
		return result;
	}
	case SDL_EVENT_MOUSE_BUTTON_DOWN: {
		if (event.button.button != SDL_BUTTON_LEFT) return result;
		const auto point = ui::ToPoint(event.button.x, event.button.y);
		if (!area.PointInRect(point)) return result;
		const SDL3::Rect findBar{area.rect.x, area.rect.y + area.rect.h - metrics.statusHeight - metrics.findHeight,
								 area.rect.w, metrics.findHeight};
		if (metrics.findHeight > 0 && findBar.PointInRect(point))
		{
			result.handled = true;
			return result;
		}
		// 本文側をクリックしたら検索を閉じ、その位置から編集に戻る。
		if (finding_) CloseFind();
		dragging_ = true;
		if (MoveCaretToPoint(point, area, textFont, false))
		{
			if (event.button.clicks >= 3) SelectLine(cursor_.line);
			else if (event.button.clicks == 2) SelectWord(cursor_);
		}
		result.handled = true;
		return result;
	}
	case SDL_EVENT_MOUSE_MOTION:
		if (!dragging_) return result;
		MoveCaretToPoint(ui::ToPoint(event.motion.x, event.motion.y), area, textFont, true);
		result.handled = true;
		return result;
	case SDL_EVENT_MOUSE_BUTTON_UP:
		if (!dragging_) return result;
		dragging_ = false;
		result.handled = true;
		return result;
	default: return result;
	}
}
