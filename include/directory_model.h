#pragma once

#include <algorithm>
#include <cstdint>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "path_util.h"
#include "ui_types.h"

inline bool IsDigit(unsigned char c) { return c >= '0' && c <= '9'; }

inline unsigned char LowerAscii(unsigned char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; }

// Windowsのエクスプローラー風に、数字部分を数値として比較する
bool LessNameNatural(std::string_view a, std::string_view b);

inline bool IsHiddenName(std::string_view name) { return name.size() > 1 && name.front() == '.'; }

enum class EntryType
{
	Directory,
	Image,
	Executable,
	File,
	SymLink,
	Other,
};

inline std::string_view TypeText(EntryType type)
{
	switch (type)
	{
	case EntryType::Directory: return "フォルダ";
	case EntryType::Image: return "画像";
	case EntryType::Executable: return "アプリ";
	case EntryType::File: return "ファイル";
	case EntryType::SymLink: return "リンク";
	case EntryType::Other: return "その他";
	}
	return {};
}

// 1行 = 1ファイル。生の値（ソート用）と表示文字列（描画用）を両方持つ。
struct FileEntry
{
	fs::path path;
	std::string name;
	EntryType type = EntryType::Other;

	std::uintmax_t size = 0;
	fs::file_time_type modified{};

	std::string sizeText;
	std::string dateText;
};

enum class SortKey
{
	Name,
	Type,
	Modified,
	Size,
};

struct SortState
{
	SortKey key = SortKey::Name;
	bool ascending = true;
};

// 開いているディレクトリのスナップショットと、カーソル・選択・並び順。
// ".." は実ファイルではなく「上へ移動する操作」として先頭行に仮想的に表示する。
// "." は保持しない。
class DirectoryModel
{
	fs::path current_;
	std::vector<FileEntry> entries_;
	std::vector<std::size_t> visible_;
	std::set<std::string> selection_;
	std::size_t cursor_ = 0;
	// Shift+クリックの範囲選択の起点。カーソル移動や通常の選択操作で更新し、
	// 範囲選択中はカーソルだけを動かして起点を保つ。
	std::size_t selectionAnchor_ = 0;
	SortState sort_{};
	bool showHidden_ = false;
	std::string filterText_;
	std::string error_;

	std::size_t ParentOffset() const { return hasParent() ? 1u : 0u; }

	void RebuildVisible();
	bool ContainsName(const std::string &name) const;
	std::string CursorKey() const;
	void RestoreCursor(const std::string &key);
	void AddEntry(const fs::directory_entry &entry);
	void SortEntries();

  public:
	DirectoryModel();

	bool open(const fs::path &directory, bool keepPosition = false);
	bool refresh(bool keepPosition = true);
	bool goParent();
	bool activate(std::size_t row);

	bool hasParent() const
	{
		const auto parent = current_.parent_path();
		return !parent.empty() && parent != current_;
	}

	fs::path parent() const { return current_.parent_path(); }
	const fs::path &current() const { return current_; }
	std::string currentText() const;
	const std::string &error() const { return error_; }

	std::size_t rowCount() const { return ParentOffset() + visible_.size(); }
	bool isParentRow(std::size_t row) const { return ParentOffset() == 1 && row == 0; }

	const FileEntry *entryAt(std::size_t row) const
	{
		if (isParentRow(row)) return nullptr;
		const auto index = row - ParentOffset();
		if (index >= visible_.size()) return nullptr;
		return &entries_[visible_[index]];
	}

	std::string nameAt(std::size_t row) const
	{
		if (isParentRow(row)) return "..";
		const auto *entry = entryAt(row);
		return entry ? entry->name : std::string{};
	}

	std::string_view typeTextAt(std::size_t row) const
	{
		if (isParentRow(row)) return "上へ";
		const auto *entry = entryAt(row);
		return entry ? TypeText(entry->type) : std::string_view{};
	}

	std::string dateAt(std::size_t row) const
	{
		const auto *entry = entryAt(row);
		return entry ? entry->dateText : std::string{};
	}

	std::string sizeAt(std::size_t row) const
	{
		const auto *entry = entryAt(row);
		return entry ? entry->sizeText : std::string{};
	}

	std::size_t cursor() const { return cursor_; }

	void setCursor(std::size_t row)
	{
		cursor_ = std::min(row, rowCount() ? rowCount() - 1 : 0);
		selectionAnchor_ = cursor_;
	}

	void moveCursor(ui::Delta delta)
	{
		if (rowCount() == 0)
		{
			cursor_ = 0;
			selectionAnchor_ = 0;
			return;
		}
		cursor_ = ui::Shift(cursor_, delta, rowCount() - 1);
		selectionAnchor_ = cursor_;
	}

	bool isSelected(std::size_t row) const
	{
		const auto *entry = entryAt(row);
		return entry && selection_.contains(entry->name);
	}

	void toggleSelection(std::size_t row)
	{
		const auto *entry = entryAt(row);
		if (!entry) return;
		selectionAnchor_ = row;
		if (!selection_.insert(entry->name).second) selection_.erase(entry->name);
	}

	// 現在のカーソル（直前の起点）から row までの範囲を選択する。
	// additive が true なら既存の選択を残して範囲を追加する。
	void selectRange(std::size_t row, bool additive = false);
	void selectAll();
	void clearSelection() { selection_.clear(); }

	// 選択中の項目を、一覧に表示される順序で返す。
	std::vector<fs::path> selectedPaths() const;

	const SortState &sort() const { return sort_; }
	void setSort(SortKey key, bool ascending);

	bool showHidden() const { return showHidden_; }
	void setShowHidden(bool show);

	const std::string &filterText() const { return filterText_; }
	void setFilterText(std::string filterText);
};
