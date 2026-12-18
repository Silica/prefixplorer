#include "directory_model.h"

#include <algorithm>
#include <utility>

#include "file_kind.h"

bool LessNameNatural(std::string_view a, std::string_view b)
{
	std::size_t i = 0;
	std::size_t j = 0;
	while (i < a.size() && j < b.size())
	{
		if (IsDigit(static_cast<unsigned char>(a[i])) && IsDigit(static_cast<unsigned char>(b[j])))
		{
			std::size_t ia = i;
			std::size_t ib = j;
			while (ia < a.size() && a[ia] == '0') ++ia;
			while (ib < b.size() && b[ib] == '0') ++ib;
			std::size_t da = ia;
			std::size_t db = ib;
			while (da < a.size() && IsDigit(static_cast<unsigned char>(a[da]))) ++da;
			while (db < b.size() && IsDigit(static_cast<unsigned char>(b[db]))) ++db;
			const std::size_t la = da - ia;
			const std::size_t lb = db - ib;
			if (la != lb) return la < lb;
			const int cmp = a.compare(ia, la, b, ib, lb);
			if (cmp != 0) return cmp < 0;
			i = da;
			j = db;
			continue;
		}
		const auto ca = LowerAscii(static_cast<unsigned char>(a[i]));
		const auto cb = LowerAscii(static_cast<unsigned char>(b[j]));
		if (ca != cb) return ca < cb;
		++i;
		++j;
	}
	return a.size() - i < b.size() - j;
}

namespace
{
bool ContainsFilter(std::string_view name, std::string_view filter)
{
	if (filter.empty()) return true;
	return std::search(name.begin(), name.end(), filter.begin(), filter.end(), [](char nameChar, char filterChar) {
			   return LowerAscii(static_cast<unsigned char>(nameChar)) ==
					  LowerAscii(static_cast<unsigned char>(filterChar));
		   }) != name.end();
}
} // namespace

void DirectoryModel::RebuildVisible()
{
	visible_.clear();
	visible_.reserve(entries_.size());
	for (std::size_t i = 0; i < entries_.size(); ++i)
	{
		if ((showHidden_ || !IsHiddenName(entries_[i].name)) && ContainsFilter(entries_[i].name, filterText_))
			visible_.push_back(i);
	}
}

bool DirectoryModel::ContainsName(const std::string &name) const
{
	return std::any_of(entries_.begin(), entries_.end(), [&](const FileEntry &e) { return e.name == name; });
}

std::string DirectoryModel::CursorKey() const
{
	if (cursor_ >= rowCount()) return {};
	if (isParentRow(cursor_)) return "..";
	const auto *entry = entryAt(cursor_);
	return entry ? entry->name : std::string{};
}

void DirectoryModel::RestoreCursor(const std::string &key)
{
	cursor_ = 0;
	selectionAnchor_ = 0;
	if (key.empty()) return;
	if (key == ".." && hasParent()) return;
	for (std::size_t i = 0; i < visible_.size(); ++i)
	{
		if (entries_[visible_[i]].name == key)
		{
			cursor_ = ParentOffset() + i;
			selectionAnchor_ = cursor_;
			return;
		}
	}
}

void DirectoryModel::AddEntry(const fs::directory_entry &entry)
{
	FileEntry item;
	item.path = entry.path();
	item.name = ToUtf8(item.path.filename());
	if (item.name.empty()) return;

	// 通常ファイルは1回、シンボリックリンクはリンク自体とリンク先の2回の stat で済ませる。
	platform::FileAttributes attributes;
	const bool inspected = platform::InspectPath(item.path, attributes);

	if (!inspected) item.type = EntryType::Other;
	else if (attributes.isSymlink) item.type = EntryType::SymLink;
	else if (attributes.isDirectory) item.type = EntryType::Directory;
	else if (attributes.isRegularFile)
	{
		// 種類はファイラー上で開いたときの動作に合わせる。
		if (IsImageFile(item.path)) item.type = EntryType::Image;
		else if (GetRunnableFile(item.path) != RunnableFile::None) item.type = EntryType::Executable;
		else item.type = EntryType::File;
	}
	else item.type = EntryType::Other;

	if (item.type != EntryType::Directory)
	{
		if (inspected && attributes.hasSize)
		{
			item.size = attributes.size;
			item.sizeText = FormatSize(item.size);
		}
		else
		{
			// サイズを取得できない項目を 0 B と誤表示しない。
			item.sizeText = "-";
		}
	}
	if (inspected && attributes.hasModifiedTime)
	{
		item.modified = attributes.modifiedTime;
		item.dateText = FormatTime(item.modified);
	}
	entries_.push_back(std::move(item));
}

void DirectoryModel::SortEntries()
{
	const auto key = sort_.key;
	const bool ascending = sort_.ascending;
	std::stable_sort(entries_.begin(), entries_.end(), [key, ascending](const auto &a, const auto &b) {
		const bool aDir = a.type == EntryType::Directory;
		const bool bDir = b.type == EntryType::Directory;
		if (aDir != bDir) return aDir; // フォルダーを常に先に

		int cmp = 0;
		switch (key)
		{
		case SortKey::Name:
			cmp = LessNameNatural(a.name, b.name) ? -1 : (LessNameNatural(b.name, a.name) ? 1 : 0);
			break;
		case SortKey::Type: cmp = static_cast<int>(a.type) - static_cast<int>(b.type); break;
		case SortKey::Modified: cmp = a.modified < b.modified ? -1 : (b.modified < a.modified ? 1 : 0); break;
		case SortKey::Size: cmp = a.size < b.size ? -1 : (a.size > b.size ? 1 : 0); break;
		}
		if (cmp == 0) cmp = LessNameNatural(a.name, b.name) ? -1 : (LessNameNatural(b.name, a.name) ? 1 : 0);
		return ascending ? cmp < 0 : cmp > 0;
	});
}

DirectoryModel::DirectoryModel()
{
	std::error_code ec;
	current_ = fs::current_path(ec);
	if (ec) current_ = fs::path("/");
	refresh(false);
}

bool DirectoryModel::open(const fs::path &directory, bool keepPosition)
{
	std::error_code ec;
	auto path = fs::absolute(directory, ec);
	if (ec) return false;
	path = path.lexically_normal();
	if (path != current_) filterText_.clear();
	current_ = std::move(path);
	return refresh(keepPosition);
}

bool DirectoryModel::refresh(bool keepPosition)
{
	const auto cursorKey = keepPosition ? CursorKey() : std::string{};
	auto oldSelection = selection_;
	entries_.clear();
	error_.clear();

	std::error_code ec;
	fs::directory_iterator it(current_, fs::directory_options::skip_permission_denied, ec);
	fs::directory_iterator end;
	if (ec)
	{
		error_ = ec.message();
		RebuildVisible();
		selection_.clear();
		cursor_ = 0;
		return false;
	}
	while (it != end)
	{
		AddEntry(*it);
		const auto previous = it->path();
		it.increment(ec);
		if (ec)
		{
			// 列挙の失敗は警告として残し、取得できた項目は表示する。
			if (error_.empty()) error_ = ec.message();
			ec.clear();
			if (it != end && it->path() == previous) break;
		}
	}

	SortEntries();
	RebuildVisible();

	selection_.clear();
	for (const auto &name : oldSelection)
	{
		if (ContainsName(name)) selection_.insert(name);
	}
	RestoreCursor(cursorKey);
	return error_.empty();
}

bool DirectoryModel::goParent()
{
	if (!hasParent()) return false;
	const auto childName = ToUtf8(current_.filename());
	if (!open(current_.parent_path())) return false;
	for (std::size_t row = 0; row < rowCount(); ++row)
	{
		if (!isParentRow(row) && nameAt(row) == childName)
		{
			setCursor(row);
			break;
		}
	}
	return true;
}

bool DirectoryModel::activate(std::size_t row)
{
	if (isParentRow(row)) return goParent();
	const auto *entry = entryAt(row);
	if (!entry) return false;
	std::error_code ec;
	const auto status = fs::status(entry->path, ec);
	if (!ec && fs::is_directory(status)) return open(entry->path);
	return false; // ファイルを開くのはエディタ側の役割
}

std::string DirectoryModel::currentText() const { return ToUtf8(current_); }

void DirectoryModel::selectRange(std::size_t row, bool additive)
{
	if (rowCount() == 0) return;
	row = std::min(row, rowCount() - 1);
	const std::size_t anchor = std::min(selectionAnchor_, rowCount() - 1);
	if (!additive) selection_.clear();
	const std::size_t lo = std::min(anchor, row);
	const std::size_t hi = std::max(anchor, row);
	for (std::size_t r = lo; r <= hi; ++r)
	{
		if (const auto *entry = entryAt(r)) selection_.insert(entry->name);
	}
	// 起点は保ったまま、カーソルだけをクリックした行へ移す。
	cursor_ = row;
}

void DirectoryModel::selectAll()
{
	for (std::size_t row = 0; row < rowCount(); ++row)
	{
		if (const auto *entry = entryAt(row)) selection_.insert(entry->name);
	}
}

std::vector<fs::path> DirectoryModel::selectedPaths() const
{
	std::vector<fs::path> paths;
	paths.reserve(selection_.size());
	for (const auto &entry : entries_)
		if (selection_.contains(entry.name)) paths.push_back(entry.path);
	return paths;
}

void DirectoryModel::setSort(SortKey key, bool ascending)
{
	const auto cursorKey = CursorKey();
	sort_ = {key, ascending};
	SortEntries();
	RebuildVisible();
	RestoreCursor(cursorKey);
}

void DirectoryModel::setShowHidden(bool show)
{
	const auto cursorKey = CursorKey();
	showHidden_ = show;
	RebuildVisible();
	RestoreCursor(cursorKey);
}

void DirectoryModel::setFilterText(std::string filterText)
{
	const auto cursorKey = CursorKey();
	filterText_ = std::move(filterText);
	RebuildVisible();
	RestoreCursor(cursorKey);
}
