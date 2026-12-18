#include "filer.h"

#include <algorithm>
#include <filesystem>

#include "action.h"
#include "settings.h"
#include "theme.h"

namespace
{
bool IsDirectoryEntry(const FileEntry &entry)
{
	if (entry.type == EntryType::Directory) return true;
	if (entry.type != EntryType::SymLink) return false;
	std::error_code ec;
	return std::filesystem::is_directory(entry.path, ec);
}
} // namespace

Filer::Metrics Filer::GetMetrics(SDL3::TTF::Font *font, int height) const
{
	const auto &cfg = config::Current();
	const int line = config::LineHeight(font, cfg.lineGap, cfg.minLineHeight, cfg.fallbackLineHeight);
	const int header = line + cfg.filerHeaderExtra;
	const int filter = (filterActive_ || !model_.filterText().empty()) ? line : 0;
	return {line, filter, header, ui::CountRows(height - filter - header, line)};
}

Filer::Columns Filer::GetColumns(const SDL3::Rect &area) const
{
	const auto &cfg = config::Current();
	Columns cols;
	cols.nameX = area.rect.x + cfg.filerNameInset;
	cols.sizeRight = area.rect.x + area.rect.w - cfg.filerRightInset;
	cols.sizeLeft = cols.sizeRight - cfg.filerSizeColumnWidth;
	cols.dateRight = cols.sizeLeft;
	cols.dateLeft = cols.dateRight - cfg.filerDateColumnWidth;
	cols.typeRight = cols.dateLeft;
	cols.typeLeft = cols.typeRight - cfg.filerTypeColumnWidth;
	cols.showDetails = area.rect.w >= cfg.filerDetailsMinWidth;
	return cols;
}

std::optional<SortKey> Filer::HeaderSortKeyAt(const SDL3::Point &point, const SDL3::Rect &area,
											  SDL3::TTF::Font * /*textFont*/) const
{
	if (!Contains(area, point)) return std::nullopt;
	const auto metrics = GetMetrics(nullptr, area.rect.h);
	const int localY = point.point.y - area.rect.y;
	if (localY < metrics.filterHeight || localY >= metrics.filterHeight + metrics.headerHeight) return std::nullopt;

	const auto cols = GetColumns(area);
	// 詳細列が隠れている狭い幅では、ヘッダークリックは名前ソートとして扱う。
	if (!cols.showDetails) return SortKey::Name;
	// 列境界は描画と同じ基準（右端からの固定幅）で判定する。
	if (point.point.x >= cols.sizeLeft) return SortKey::Size;
	if (point.point.x >= cols.dateLeft) return SortKey::Modified;
	if (point.point.x >= cols.typeLeft) return SortKey::Type;
	return SortKey::Name;
}

std::optional<ui::Index> Filer::RowAt(const SDL3::Point &point, const SDL3::Rect &area, SDL3::TTF::Font *font) const
{
	const auto metrics = GetMetrics(font, area.rect.h);
	const int local = point.point.y - area.rect.y - metrics.filterHeight - metrics.headerHeight;
	if (local < 0) return std::nullopt;
	const auto row = scroll_ + ui::CountRows(local, metrics.lineHeight);
	return row < model_.rowCount() ? std::optional<ui::Index>{row} : std::nullopt;
}

SDL3::Rect Filer::ListArea(const SDL3::Rect &area, SDL3::TTF::Font *font) const
{
	const auto metrics = GetMetrics(font, area.rect.h);
	const int top = metrics.filterHeight + metrics.headerHeight;
	return {area.rect.x, area.rect.y + top, area.rect.w, std::max(0, area.rect.h - top)};
}

ScrollBar::Layout Filer::VScrollLayout(const SDL3::Rect &area, SDL3::TTF::Font *font) const
{
	const auto metrics = GetMetrics(font, area.rect.h);
	return ScrollBar::Vertical(ListArea(area, font), model_.rowCount(), metrics.rows, scroll_);
}

bool Filer::HandleScrollBarEvent(const SDL_Event &event, const SDL3::Rect &area, SDL3::TTF::Font *font,
								 EventResult &result)
{
	const auto layout = VScrollLayout(area, font);
	switch (event.type)
	{
	case SDL_EVENT_MOUSE_BUTTON_DOWN: {
		if (event.button.button != SDL_BUTTON_LEFT) return false;
		const auto point = ui::ToPoint(event.button.x, event.button.y);
		if (!layout.visible || !layout.track.PointInRect(point)) return false;
		draggingScroll_ = true;
		if (const auto scroll = ScrollBar::ScrollFromClickY(layout, point.point.y)) scroll_ = *scroll;
		result.handled = true;
		return true;
	}
	case SDL_EVENT_MOUSE_MOTION:
		if (!draggingScroll_) return false;
		if (const auto scroll = ScrollBar::ScrollFromClickY(layout, ui::ToPixel(event.motion.y))) scroll_ = *scroll;
		result.handled = true;
		return true;
	case SDL_EVENT_MOUSE_BUTTON_UP:
		if (!draggingScroll_ || event.button.button != SDL_BUTTON_LEFT) return false;
		draggingScroll_ = false;
		result.handled = true;
		return true;
	default: return false;
	}
}

void Filer::UpdateLayout(const SDL3::Rect &area, SDL3::TTF::Font *font)
{
	if (area.rect.w <= 0 || area.rect.h <= 0) return;
	const auto metrics = GetMetrics(font, area.rect.h);
	pageRows_ = metrics.rows;
	if (cursorRevealed_ && model_.cursor() == revealedCursor_ && model_.current() == revealedPath_)
	{
		// カーソルもディレクトリも変わっていないときは、ホイール / タッチによる
		// スクロールを尊重して画面をカーソルへ引き戻さない。内容や領域の変化で
		// 範囲外になった分だけ丸める。
		if (metrics.rows > 0) scroll_ = ui::ClampScroll(scroll_, model_.rowCount(), metrics.rows);
		return;
	}
	scroll_ = ui::EnsureVisible(scroll_, model_.cursor(), model_.rowCount(), metrics.rows);
	revealedCursor_ = model_.cursor();
	revealedPath_ = model_.current();
	cursorRevealed_ = true;
}

Filer::EventResult Filer::PerformAction(Action action)
{
	EventResult result;
	switch (action)
	{
	case Action::MoveUp:
		model_.moveCursor(-1);
		result.handled = true;
		break;
	case Action::MoveDown:
		model_.moveCursor(1);
		result.handled = true;
		break;
	case Action::MovePageUp:
		model_.moveCursor(-ui::ToDelta(pageRows_));
		result.handled = true;
		break;
	case Action::MovePageDown:
		model_.moveCursor(ui::ToDelta(pageRows_));
		result.handled = true;
		break;
	case Action::MoveHome:
		model_.setCursor(0);
		result.handled = true;
		break;
	case Action::MoveEnd:
		model_.setCursor(model_.rowCount() ? model_.rowCount() - 1 : 0);
		result.handled = true;
		break;
	case Action::GoParent:
		model_.goParent();
		result.handled = true;
		break;
	case Action::ToggleSelection:
		model_.toggleSelection(model_.cursor());
		result.handled = true;
		break;
	case Action::SelectAll:
		model_.selectAll();
		result.handled = true;
		break;
	case Action::ClearSelection:
		model_.clearSelection();
		result.handled = true;
		break;
	case Action::Refresh:
		model_.refresh();
		result.handled = true;
		break;
	case Action::Filter:
		filterActive_ = true;
		filterInput_.SetText(model_.filterText(), true);
		result.handled = true;
		break;
	case Action::ShowContextMenu: {
		const auto row = model_.cursor();
		const auto *entry = model_.entryAt(row);
		result.handled = true;
		result.request = Request::ShowContextMenu;
		result.onEntry = entry != nullptr;
		result.path = entry ? entry->path : model_.current();
		// menuAt is left unset; App fills it from the cursor row when opened via keyboard.
		result.positionAtCursor = true;
		return result;
	}
	case Action::NewFile:
		result.handled = true;
		if (model_.error().empty())
		{
			result.request = Request::NewFile;
			result.path = model_.current();
			result.positionAtCursor = true;
		}
		return result;
	case Action::NewFolder:
		result.handled = true;
		if (model_.error().empty())
		{
			result.request = Request::NewFolder;
			result.path = model_.current();
			result.positionAtCursor = true;
		}
		return result;
	case Action::Rename: {
		const auto *entry = model_.entryAt(model_.cursor());
		result.handled = true;
		if (entry)
		{
			result.request = Request::Rename;
			result.path = entry->path;
			result.onEntry = true;
			result.positionAtCursor = true;
		}
		return result;
	}
	case Action::Delete: {
		const auto *entry = model_.entryAt(model_.cursor());
		result.handled = true;
		if (entry)
		{
			result.request = Request::Delete;
			result.path = entry->path;
			result.onEntry = true;
			result.positionAtCursor = true;
		}
		return result;
	}
	case Action::Activate:
	case Action::ActivateInNewTab:
	case Action::ActivateInOppositePanel: result = ActivateRow(model_.cursor(), action); break;
	default: break;
	}
	return result;
}

Filer::EventResult Filer::ActivateRow(ui::Index row, Action action)
{
	EventResult result;
	result.handled = true;
	const bool parent = model_.isParentRow(row);
	const auto *entry = model_.entryAt(row);
	const bool directory = entry && IsDirectoryEntry(*entry);
	if ((parent || directory) && action != Action::Activate)
	{
		result.request =
			action == Action::ActivateInNewTab ? Request::OpenDirectoryInNewTab : Request::OpenDirectoryInOppositePanel;
		result.path = parent ? model_.parent() : entry->path;
	}
	else if (entry && !directory)
	{
		result.request =
			action == Action::ActivateInOppositePanel ? Request::OpenFileInOppositePanel : Request::OpenFileInNewTab;
		result.path = entry->path;
	}
	else
	{
		model_.activate(row);
	}
	return result;
}

std::optional<ui::Index> Filer::RowAtPoint(const SDL3::Point &point, const SDL3::Rect &area,
										   SDL3::TTF::Font *textFont) const
{ return RowAt(point, area, textFont); }

SDL3::Rect Filer::RowRect(ui::Index row, const SDL3::Rect &area, SDL3::TTF::Font *textFont) const
{
	const auto metrics = GetMetrics(textFont, area.rect.h);
	int offset = 0;
	if (row >= scroll_) offset = ui::ToDelta(row - scroll_);
	else offset = -ui::ToDelta(scroll_ - row);
	const int y = area.rect.y + metrics.filterHeight + metrics.headerHeight + offset * metrics.lineHeight;
	return {area.rect.x, y, area.rect.w, metrics.lineHeight};
}

Filer::EventResult Filer::HandleEventWithResult(const SDL_Event &event, const SDL3::Rect &area,
												SDL3::TTF::Font *textFont)
{
	EventResult result;
	if (HandleScrollBarEvent(event, area, textFont, result)) return result;
	switch (event.type)
	{
	case SDL_EVENT_TEXT_INPUT:
		if (!filterActive_) return result;
		{
			const auto edit = filterInput_.HandleEvent(event);
			if (edit.textChanged) model_.setFilterText(filterInput_.Text());
			result.handled = edit.handled;
		}
		return result;
	case SDL_EVENT_KEY_DOWN:
		if (!filterActive_) return result;
		switch (event.key.key)
		{
		case SDLK_RETURN:
		case SDLK_KP_ENTER:
			filterActive_ = false;
			result.handled = true;
			return result;
		case SDLK_ESCAPE:
			filterActive_ = false;
			filterInput_.Clear();
			model_.setFilterText({});
			result.handled = true;
			return result;
		default: break;
		}
		{
			const auto edit = filterInput_.HandleEvent(event);
			if (edit.textChanged) model_.setFilterText(filterInput_.Text());
			result.handled = edit.handled;
		}
		return result;
	case SDL_EVENT_MOUSE_BUTTON_DOWN: {
		const auto point = ui::ToPoint(event.button.x, event.button.y);
		if (!Contains(area, point)) return result;
		const auto filterHeight = GetMetrics(textFont, area.rect.h).filterHeight;
		if (filterHeight > 0 && point.point.y < area.rect.y + filterHeight && event.button.button == SDL_BUTTON_LEFT)
		{
			if (!filterActive_)
			{
				filterActive_ = true;
				filterInput_.SetText(model_.filterText(), false);
			}
			const auto cols = GetColumns(area);
			const int prefixWidth = TextWidth(textFont, "フィルター: ");
			const int textX = cols.nameX + prefixWidth;
			const int available = std::max(0, area.rect.x + area.rect.w - textX - config::Current().filerRightInset);
			filterInput_.HandleClickLocalX(point.point.x - textX, textFont, available, 16);
			result.handled = true;
			return result;
		}
		if (filterActive_) filterActive_ = false;
		const bool right = event.button.button == SDL_BUTTON_RIGHT;
		const bool middle = event.button.button == SDL_BUTTON_MIDDLE;
		const bool side = event.button.button == SDL_BUTTON_X1;
		if (event.button.button != SDL_BUTTON_LEFT && !right && !middle && !side) return result;

		const auto row = RowAt(point, area, textFont);
		if (right)
		{
			result.handled = true;
			result.request = Request::ShowContextMenu;
			result.menuAt = point;
			if (row)
			{
				model_.setCursor(*row);
				if (const auto *entry = model_.entryAt(*row))
				{
					result.path = entry->path;
					result.onEntry = true;
				}
			}
			if (!result.onEntry) result.path = model_.current();
			return result;
		}

		if (middle)
		{
			result.handled = true;
			if (row)
			{
				model_.setCursor(*row);
				if (model_.isParentRow(*row))
				{
					result.request = Request::OpenDirectoryInNewTab;
					result.path = model_.parent();
				}
				else if (const auto *entry = model_.entryAt(*row))
				{
					result.request =
						IsDirectoryEntry(*entry) ? Request::OpenDirectoryInNewTab : Request::OpenFileInNewTab;
					result.path = entry->path;
				}
			}
			return result;
		}

		if (side)
		{
			result.handled = true;
			model_.goParent();
			return result;
		}

		if (row)
		{
			const auto mod = SDL_GetModState();
			const bool ctrl = (mod & SDL_KMOD_CTRL) != 0;
			const bool shift = (mod & SDL_KMOD_SHIFT) != 0;
			// ダブルクリックは修飾キーより優先する。Ctrl+クリックは選択の切り替えだが、
			// Ctrl+ダブルクリックは新しいタブ、Shift+ダブルクリックは反対側のパネルで開く。
			if (event.button.clicks >= doubleClickCount)
			{
				model_.setCursor(*row);
				Action action = Action::Activate;
				if (shift) action = Action::ActivateInOppositePanel;
				else if (ctrl) action = Action::ActivateInNewTab;
				return ActivateRow(*row, action);
			}
			if (shift)
			{
				// Shift+クリックは起点からクリックした行までの範囲選択。
				// Ctrl を併用した場合は既存の選択を残して追加する。
				model_.selectRange(*row, ctrl);
				result.handled = true;
				return result;
			}
			if (ctrl)
			{
				// Ctrl+クリックは Space と同じく選択の切り替え。
				model_.setCursor(*row);
				model_.toggleSelection(*row);
				result.handled = true;
				return result;
			}
			model_.setCursor(*row);
			if (!model_.isParentRow(*row))
			{
				if (model_.isSelected(*row)) result.dragPaths = model_.selectedPaths();
				else if (const auto *entry = model_.entryAt(*row)) result.dragPaths = {entry->path};
			}
		}
		else if (const auto sortKey = HeaderSortKeyAt(point, area, textFont))
		{
			const auto &current = model_.sort();
			const bool ascending = (current.key == *sortKey) ? !current.ascending : true;
			model_.setSort(*sortKey, ascending);
		}
		result.handled = true;
		return result;
	}
	case SDL_EVENT_MOUSE_WHEEL:
		if (!Contains(area, ui::ToPoint(event.wheel.mouse_x, event.wheel.mouse_y))) return result;
		{
			const auto rows = GetMetrics(textFont, area.rect.h).rows;
			scroll_ = ui::Shift(scroll_, ui::WheelDelta(event), ui::MaxScroll(model_.rowCount(), rows));
		}
		result.handled = true;
		return result;
	default: return result;
	}
}

void Filer::Draw(SDL3::Renderer &renderer, SDL3::Rect area, SDL3::TTF::Font *textFont, TextRenderer &textRenderer,
				 bool panelFocused)
{
	if (area.rect.w <= 0 || area.rect.h <= 0) return;
	auto clip = renderer.EnterClip(area);
	const auto metrics = GetMetrics(textFont, area.rect.h);
	const auto &cfg = config::Current();
	const auto cols = GetColumns(area);

	renderer.SetDrawColor(Theme::BackGround);
	renderer.FillRect(area);

	if (metrics.filterHeight > 0)
	{
		renderer.SetDrawColor(Theme::FocusedTextBackGround);
		renderer.FillRect(SDL3::Rect{area.rect.x, area.rect.y, area.rect.w, metrics.filterHeight});
		const std::string prefix = "フィルター: ";
		const int prefixWidth = TextWidth(textFont, prefix);
		const int textX = cols.nameX + prefixWidth;
		const int available = std::max(0, area.rect.x + area.rect.w - textX - cfg.filerRightInset);
		if (filterActive_) filterInput_.EnsureCaretVisible(textFont, available, 16);
		textRenderer.Draw(renderer, textFont, prefix, {cols.nameX, area.rect.y + cfg.filerHeaderTextInsetY},
						  filterActive_ ? Theme::FocusedText : Theme::Text);
		textRenderer.Draw(renderer, textFont,
						  filterInput_.Text().empty() && !filterActive_ ? model_.filterText() : filterInput_.Text(),
						  {textX - (filterActive_ ? ui::ToDelta(filterInput_.ScrollX()) : 0),
						   area.rect.y + cfg.filerHeaderTextInsetY},
						  filterActive_ ? Theme::FocusedText : Theme::Text);
		if (filterActive_)
		{
			const int caretX = textX + filterInput_.CaretX(textFont);
			renderer.SetDrawColor(Theme::FocusedText);
			renderer.FillRect(
				SDL3::Rect{caretX, area.rect.y + cfg.filerHeaderTextInsetY, 2, std::max(2, metrics.lineHeight - 4)});
		}
	}

	renderer.SetDrawColor(Theme::FocusedTextBackGround);
	const int headerY = area.rect.y + metrics.filterHeight;
	renderer.FillRect(SDL3::Rect{area.rect.x, headerY, area.rect.w, metrics.headerHeight});

	const auto drawHeader = [&](std::string_view base, SortKey key, int x, const SDL3::Color &color) {
		std::string label(base);
		if (model_.sort().key == key) label += model_.sort().ascending ? " ▲" : " ▼";
		textRenderer.Draw(renderer, textFont, label, {x, headerY + cfg.filerHeaderTextInsetY}, color);
	};
	const auto headerColor = [&](SortKey key) -> const SDL3::Color & {
		return model_.sort().key == key ? Theme::FocusedText : Theme::Text;
	};

	drawHeader("名前", SortKey::Name, cols.nameX, headerColor(SortKey::Name));
	if (cols.showDetails)
	{
		const std::string typeLabel =
			std::string("種類") + (model_.sort().key == SortKey::Type ? (model_.sort().ascending ? " ▲" : " ▼") : "");
		const std::string dateLabel =
			std::string("更新日時") +
			(model_.sort().key == SortKey::Modified ? (model_.sort().ascending ? " ▲" : " ▼") : "");
		const std::string sizeLabel =
			std::string("サイズ") + (model_.sort().key == SortKey::Size ? (model_.sort().ascending ? " ▲" : " ▼") : "");
		textRenderer.Draw(renderer, textFont, typeLabel,
						  {cols.typeRight - TextWidth(textFont, typeLabel), headerY + cfg.filerHeaderTextInsetY},
						  headerColor(SortKey::Type));
		textRenderer.Draw(renderer, textFont, dateLabel,
						  {cols.dateRight - TextWidth(textFont, dateLabel), headerY + cfg.filerHeaderTextInsetY},
						  headerColor(SortKey::Modified));
		textRenderer.Draw(renderer, textFont, sizeLabel,
						  {cols.sizeRight - TextWidth(textFont, sizeLabel), headerY + cfg.filerHeaderTextInsetY},
						  headerColor(SortKey::Size));
	}

	renderer.SetDrawColor(Theme::DisabledText);
	const int lineY = headerY + metrics.headerHeight;
	renderer.Line(ui::ToFPoint({area.rect.x, lineY}), ui::ToFPoint({area.rect.x + area.rect.w, lineY}));

	const auto lastRow = std::min(model_.rowCount(), scroll_ + metrics.rows);
	for (auto row = scroll_; row < lastRow; ++row)
	{
		const int y =
			area.rect.y + metrics.filterHeight + metrics.headerHeight + ui::ToDelta(row - scroll_) * metrics.lineHeight;
		const bool focused = row == model_.cursor();
		const bool selected = model_.isSelected(row);
		if (focused || selected)
		{
			renderer.SetDrawColor(Theme::FocusedTextBackGround);
			renderer.FillRect(SDL3::Rect{area.rect.x, y, area.rect.w, metrics.lineHeight});
			if (focused && panelFocused)
			{
				renderer.SetDrawColor(Theme::FocusAccent);
				renderer.Rect(SDL3::Rect{area.rect.x, y, area.rect.w, metrics.lineHeight});
			}
		}

		const SDL3::Color &color =
			focused ? Theme::FocusedText : (model_.isParentRow(row) ? Theme::DisabledText : Theme::Text);
		const auto type = model_.typeTextAt(row);
		const auto date = model_.dateAt(row);
		const auto size = model_.sizeAt(row);
		const int rowY = y + cfg.filerRowTextInsetY;
		const int nameWidth = cols.showDetails ? cols.typeLeft - cols.nameX - cfg.filerNameInset
											   : area.rect.x + area.rect.w - cols.nameX - cfg.filerRightInset;
		const auto name = utf8::Ellipsize(model_.nameAt(row), nameWidth,
										  [textFont](std::string_view text) { return TextWidth(textFont, text); });
		textRenderer.Draw(renderer, textFont, name, {cols.nameX, rowY}, color);
		if (cols.showDetails)
		{
			textRenderer.Draw(renderer, textFont, type, {cols.typeRight - TextWidth(textFont, type), rowY}, color);
			textRenderer.Draw(renderer, textFont, date, {cols.dateRight - TextWidth(textFont, date), rowY}, color);
			textRenderer.Draw(renderer, textFont, size, {cols.sizeRight - TextWidth(textFont, size), rowY}, color);
		}
	}

	if (!model_.error().empty())
	{
		const int y = area.rect.y + area.rect.h - metrics.lineHeight;
		textRenderer.Draw(renderer, textFont, model_.error(), {cols.nameX, y}, SDL3::Color::Red);
	}

	ScrollBar::Draw(renderer, VScrollLayout(area, textFont), draggingScroll_);
}

bool Filer::HandleEvent(const SDL_Event &event, const SDL3::Rect &area, SDL3::TTF::Font *textFont)
{ return HandleEventWithResult(event, area, textFont).handled; }
