#include <SDL3/SDL_keyboard.h>
#include <doctest/doctest.h>

#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "directory_model.h"
#include "file_kind.h"
#include "filer.h"
#include "input_map.h"
#include "settings.h"
#include "tab.h"
#include "test_support.h"

using namespace test_support;

TEST_CASE("自然順ソート: 数字部分を数値として比較する")
{
	CHECK(LessNameNatural("file2", "file10"));
	CHECK_FALSE(LessNameNatural("file10", "file2"));

	// 大文字小文字は区別しない。
	CHECK(LessNameNatural("File2", "file10"));
	CHECK(LessNameNatural("file2", "File10"));
	CHECK_FALSE(LessNameNatural("FILE10", "file10"));
	CHECK_FALSE(LessNameNatural("file10", "FILE10"));

	// 先頭の 0 は数値比較では無視する。
	CHECK_FALSE(LessNameNatural("a001", "a1"));
	CHECK_FALSE(LessNameNatural("a1", "a001"));
	CHECK(LessNameNatural("a", "a1"));
	CHECK(LessNameNatural("a1", "a2"));

	// 数字が複数ある場合も各ブロックを数値として比較する。
	CHECK(LessNameNatural("v1.2", "v1.10"));
	CHECK(LessNameNatural("1.2.3", "1.10.0"));
	CHECK(LessNameNatural("2-9", "2-10"));

	// 先頭が数字・空文字・完全一致の境界。
	CHECK(LessNameNatural("2file", "10file"));
	CHECK(LessNameNatural("", "a"));
	CHECK_FALSE(LessNameNatural("same", "same"));
}

TEST_CASE("隠しファイル判定")
{
	CHECK(IsHiddenName(".hidden"));
	CHECK(IsHiddenName(".gitignore"));
	CHECK_FALSE(IsHiddenName("file.txt"));
	CHECK_FALSE(IsHiddenName("."));
	CHECK_FALSE(IsHiddenName("a.b"));
}

TEST_CASE("ファイラー: .cmd も .bat と同様にバッチとして扱う")
{
	CHECK(GetRunnableFile(PathFromUtf8("run.bat")) == RunnableFile::Batch);
	CHECK(GetRunnableFile(PathFromUtf8("run.cmd")) == RunnableFile::Batch);
	CHECK(GetRunnableFile(PathFromUtf8("RUN.CMD")) == RunnableFile::Batch);
}

TEST_CASE("DirectoryModel: フォルダー優先・自然順・隠しファイル")
{
	TempDir temp;
	const auto root = temp.path();
	std::filesystem::create_directories(root / "sub");
	WriteFile(root / "file1.txt", "1");
	WriteFile(root / "file2.txt", "22");
	WriteFile(root / "file10.txt", "333");
	WriteFile(root / ".hidden", "");

	DirectoryModel model;
	REQUIRE(model.open(root));
	CHECK(model.current().filename() == root.filename());
	CHECK(model.hasParent());
	CHECK(model.rowCount() == 5);

	CHECK(model.nameAt(0) == "..");
	CHECK(model.nameAt(1) == "sub");
	CHECK(model.nameAt(2) == "file1.txt");
	CHECK(model.nameAt(3) == "file2.txt");
	CHECK(model.nameAt(4) == "file10.txt");
	CHECK(model.typeTextAt(1) == "フォルダ");
	CHECK(model.typeTextAt(2) == "ファイル");
	CHECK(model.sizeAt(1).empty()); // フォルダーはサイズ表示しない
	CHECK(model.sizeAt(2) == "1 B");

	model.toggleSelection(2);
	CHECK(model.isSelected(2));
	const auto selected = model.selectedPaths();
	REQUIRE(selected.size() == 1);
	CHECK(selected.front().filename() == "file1.txt");

	// 隠しファイルは既定では表示しない。
	CHECK_FALSE(model.showHidden());
	model.setShowHidden(true);
	CHECK(model.rowCount() == 6);
	CHECK(model.nameAt(2) == ".hidden");
	CHECK(model.nameAt(3) == "file1.txt");
	model.setShowHidden(false);
	CHECK(model.rowCount() == 5);

	// サイズの降順。フォルダーは常に先頭に残る。
	model.setSort(SortKey::Size, false);
	CHECK(model.nameAt(1) == "sub");
	CHECK(model.nameAt(2) == "file10.txt");
	CHECK(model.nameAt(3) == "file2.txt");
	CHECK(model.nameAt(4) == "file1.txt");
}

TEST_CASE("DirectoryModel: ソートと隠し表示切替でカーソル位置を維持する")
{
	TempDir temp;
	const auto root = temp.path();
	std::filesystem::create_directories(root / "sub");
	WriteFile(root / "a.txt", "1");
	WriteFile(root / "b.txt", "22");
	WriteFile(root / ".hidden", "");

	DirectoryModel model;
	REQUIRE(model.open(root));
	model.setCursor(3); // b.txt
	REQUIRE(model.nameAt(model.cursor()) == "b.txt");

	model.setSort(SortKey::Size, false);
	CHECK(model.nameAt(model.cursor()) == "b.txt");

	model.setShowHidden(true);
	CHECK(model.nameAt(model.cursor()) == "b.txt");

	// 隠しファイルを選んでから非表示に戻すと、対象が消えるので先頭に戻る。
	const auto hiddenRow = [&]() -> std::size_t {
		for (std::size_t i = 0; i < model.rowCount(); ++i)
			if (model.nameAt(i) == ".hidden") return i;
		return model.rowCount();
	}();
	REQUIRE(hiddenRow < model.rowCount());
	model.setCursor(hiddenRow);
	REQUIRE(model.nameAt(model.cursor()) == ".hidden");
	model.setShowHidden(false);
	CHECK(model.cursor() == 0);
}

TEST_CASE("DirectoryModel: ファイル名の部分一致で絞り込み、クリア後に全項目を表示する")
{
	TempDir temp;
	const auto root = temp.path();
	std::filesystem::create_directories(root / "target-folder");
	WriteFile(root / "Beta.TXT", "");
	WriteFile(root / PathFromUtf8("日本語ファイル.txt"), "");
	WriteFile(root / ".hidden-target", "");
	WriteFile(root / "other.txt", "");

	DirectoryModel model;
	REQUIRE(model.open(root));

	model.setFilterText("TA");
	CHECK(model.rowCount() == 3); // 親行、target-folder、Beta.TXT
	CHECK(model.nameAt(0) == "..");
	CHECK(model.nameAt(1) == "target-folder");
	CHECK(model.nameAt(2) == "Beta.TXT");

	model.setFilterText("本語");
	CHECK(model.rowCount() == 2);
	CHECK(model.nameAt(1) == "日本語ファイル.txt");

	model.setFilterText("hidden");
	CHECK(model.rowCount() == 1); // 隠しファイルは従来どおり非表示
	model.setShowHidden(true);
	CHECK(model.rowCount() == 2);
	CHECK(model.nameAt(1) == ".hidden-target");

	model.setFilterText({});
	CHECK(model.rowCount() == 6);
}

TEST_CASE("DirectoryModel: ディレクトリ移動時にフィルターを解除し、再読み込みでは維持する")
{
	TempDir temp;
	const auto root = temp.path();
	const auto child = root / "child";
	std::filesystem::create_directories(child);
	WriteFile(root / "outer.txt", "");
	WriteFile(child / "inner.txt", "");

	DirectoryModel model;
	REQUIRE(model.open(root));
	model.setFilterText("outer");
	REQUIRE(model.rowCount() == 2);

	REQUIRE(model.refresh());
	CHECK(model.filterText() == "outer");
	CHECK(model.rowCount() == 2);

	REQUIRE(model.open(root));
	CHECK(model.filterText() == "outer");

	REQUIRE(model.open(child));
	CHECK(model.filterText().empty());
	CHECK(model.rowCount() == 2);
	CHECK(model.nameAt(1) == "inner.txt");

	model.setFilterText("inner");
	REQUIRE(model.goParent());
	CHECK(model.filterText().empty());
	CHECK(model.rowCount() == 3);
}

TEST_CASE("DirectoryModel: refresh で選択とカーソルを維持し、消えた選択は落とす")
{
	TempDir temp;
	const auto root = temp.path();
	WriteFile(root / "a.txt", "1");
	WriteFile(root / "b.txt", "2");
	WriteFile(root / "c.txt", "3");

	DirectoryModel model;
	REQUIRE(model.open(root));
	model.setCursor(2);       // b.txt
	model.toggleSelection(1); // a.txt
	model.toggleSelection(2); // b.txt
	REQUIRE(model.nameAt(model.cursor()) == "b.txt");
	REQUIRE(model.selectedPaths().size() == 2);

	std::filesystem::remove(root / "b.txt");
	REQUIRE(model.refresh(true));

	// カーソル対象が消えた場合は先頭に戻り、消えた選択だけが落ちる。
	CHECK(model.cursor() == 0);
	const auto selected = model.selectedPaths();
	REQUIRE(selected.size() == 1);
	CHECK(selected.front().filename() == "a.txt");
}

TEST_CASE("DirectoryModel: selectedPaths は表示順で返る")
{
	TempDir temp;
	const auto root = temp.path();
	WriteFile(root / "a.txt", "1");
	WriteFile(root / "b.txt", "2");
	WriteFile(root / "c.txt", "3");

	DirectoryModel model;
	REQUIRE(model.open(root));
	model.toggleSelection(3); // c
	model.toggleSelection(1); // a
	const auto selected = model.selectedPaths();
	REQUIRE(selected.size() == 2);
	CHECK(selected[0].filename() == "a.txt");
	CHECK(selected[1].filename() == "c.txt");
}

TEST_CASE("DirectoryModel: フォルダーを開く")
{
	TempDir temp;
	const auto root = temp.path();
	const auto sub = root / "sub";
	std::filesystem::create_directories(root / "another");
	std::filesystem::create_directories(sub);
	WriteFile(sub / "inner.txt", "");

	DirectoryModel model;
	REQUIRE(model.open(root));
	REQUIRE(model.activate(2));

	CHECK(model.current().filename() == "sub");
	CHECK(model.rowCount() == 2);
	CHECK(model.nameAt(0) == "..");
	CHECK(model.nameAt(1) == "inner.txt");

	REQUIRE(model.goParent());
	CHECK(model.current() == std::filesystem::absolute(root).lexically_normal());
	CHECK(model.nameAt(model.cursor()) == "sub");
}

TEST_CASE("DirectoryModel: activate と open の失敗・境界")
{
	TempDir temp;
	const auto root = temp.path();
	WriteFile(root / "file.txt", "x");

	DirectoryModel model;
	REQUIRE(model.open(root));

	// ファイル行はエディタ側の責務なので activate は false。
	CHECK_FALSE(model.activate(1));
	CHECK(model.current().filename() == root.filename());

	// 存在しないパスを開いた場合は false になり、current は正規化されたパスになる。
	// （refresh に失敗しても error が残る）
	CHECK_FALSE(model.open(root / "missing"));
	CHECK(model.current() == std::filesystem::absolute(root / "missing").lexically_normal());
	CHECK_FALSE(model.error().empty());
}

TEST_CASE("DirectoryModel: goParent の境界")
{
	// ルート近辺のディレクトリは親を持たないことがある。
	DirectoryModel rootModel;
	REQUIRE(rootModel.open(std::filesystem::path("/")));
	if (!rootModel.hasParent()) { CHECK_FALSE(rootModel.goParent()); }

	TempDir temp;
	const auto root = temp.path();
	const auto sub = root / "sub";
	std::filesystem::create_directories(sub);
	DirectoryModel model;
	REQUIRE(model.open(sub));
	REQUIRE(model.hasParent());
	REQUIRE(model.goParent());
	CHECK(model.current() == std::filesystem::absolute(root).lexically_normal());
}

TEST_CASE("Filer: 存在しないディレクトリでは作成操作を出さず親へ移動できる")
{
	TempDir temp;
	Filer filer;
	REQUIRE_FALSE(filer.Model().open(temp.path() / "missing"));

	const auto newFile = filer.PerformAction(Action::NewFile);
	CHECK(newFile.handled);
	CHECK(newFile.request == Filer::Request::None);

	const auto newFolder = filer.PerformAction(Action::NewFolder);
	CHECK(newFolder.handled);
	CHECK(newFolder.request == Filer::Request::None);

	CHECK(filer.PerformAction(Action::GoParent).handled);
	CHECK(filer.Model().current() == std::filesystem::absolute(temp.path()).lexically_normal());
	CHECK(filer.Model().error().empty());
}

TEST_CASE("Filer: フィルター入力を部分一致に適用し、Esc で解除する")
{
	TempDir temp;
	WriteFile(temp.path() / "alpha.txt", "");
	WriteFile(temp.path() / "beta.txt", "");
	Filer filer;
	REQUIRE(filer.Model().open(temp.path()));

	CHECK(filer.PerformAction(Action::Filter).handled);
	CHECK(filer.FilterActive());

	SDL_Event input{};
	input.type = SDL_EVENT_TEXT_INPUT;
	input.text.text = "ta";
	const SDL3::Rect area{0, 0, 400, 300};
	CHECK(filer.HandleEventWithResult(input, area, nullptr).handled);
	CHECK(filer.Model().rowCount() == 2); // 親行と beta.txt

	SDL_Event escape{};
	escape.type = SDL_EVENT_KEY_DOWN;
	escape.key.key = SDLK_ESCAPE;
	CHECK(filer.HandleEventWithResult(escape, area, nullptr).handled);
	CHECK_FALSE(filer.FilterActive());
	CHECK(filer.Model().filterText().empty());
	CHECK(filer.Model().rowCount() == 3);
}

TEST_CASE("Filer: フィルター入力でカーソル移動/削除ができる")
{
	TempDir temp;
	WriteFile(temp.path() / "alpha.txt", "");
	WriteFile(temp.path() / "beta.txt", "");
	Filer filer;
	REQUIRE(filer.Model().open(temp.path()));
	const SDL3::Rect area{0, 0, 400, 300};

	CHECK(filer.PerformAction(Action::Filter).handled);
	SDL_Event input{};
	input.type = SDL_EVENT_TEXT_INPUT;
	input.text.text = "ba";
	CHECK(filer.HandleEventWithResult(input, area, nullptr).handled);
	CHECK(filer.Model().filterText() == "ba");

	SDL_Event key{};
	key.type = SDL_EVENT_KEY_DOWN;
	key.key.key = SDLK_LEFT;
	CHECK(filer.HandleEventWithResult(key, area, nullptr).handled);
	input.text.text = "e";
	CHECK(filer.HandleEventWithResult(input, area, nullptr).handled);
	CHECK(filer.Model().filterText() == "bea"); // no match except maybe none

	key.key.key = SDLK_BACKSPACE;
	CHECK(filer.HandleEventWithResult(key, area, nullptr).handled);
	CHECK(filer.Model().filterText() == "ba");

	key.key.key = SDLK_HOME;
	CHECK(filer.HandleEventWithResult(key, area, nullptr).handled);
	key.key.key = SDLK_DELETE;
	CHECK(filer.HandleEventWithResult(key, area, nullptr).handled);
	CHECK(filer.Model().filterText() == "a");
}

TEST_CASE("Filer: フィルター欄クリックでキャレット位置を移動できる")
{
	TempDir temp;
	WriteFile(temp.path() / "alpha.txt", "");
	Filer filer;
	REQUIRE(filer.Model().open(temp.path()));
	const SDL3::Rect area{0, 0, 400, 300};

	CHECK(filer.PerformAction(Action::Filter).handled);
	SDL_Event input{};
	input.type = SDL_EVENT_TEXT_INPUT;
	input.text.text = "abcd";
	CHECK(filer.HandleEventWithResult(input, area, nullptr).handled);
	CHECK(filer.Model().filterText() == "abcd");

	// 「フィルター: 」の後、1文字分(フォールバック幅8px)の位置をクリック。
	const auto &cfg = config::Current();
	const int prefixWidth = TextWidth(nullptr, "フィルター: ");
	const int textX = area.rect.x + cfg.filerNameInset + prefixWidth;
	SDL_Event click{};
	click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
	click.button.button = SDL_BUTTON_LEFT;
	click.button.clicks = 1;
	click.button.x = ui::ToFloat(textX + 8);
	click.button.y = ui::ToFloat(area.rect.y + 1);
	CHECK(filer.HandleEventWithResult(click, area, nullptr).handled);
	CHECK(filer.FilterActive());

	input.text.text = "X";
	CHECK(filer.HandleEventWithResult(input, area, nullptr).handled);
	CHECK(filer.Model().filterText() == "aXbcd");
}

TEST_CASE("Filer: middle click opens files and directories in a new tab")
{
	TempDir temp;
	const auto filePath = temp.path() / "image.png";
	const auto directoryPath = temp.path() / "folder";
	WriteFile(filePath, "");
	std::filesystem::create_directories(directoryPath);

	Filer filer;
	REQUIRE(filer.Model().open(temp.path()));
	const SDL3::Rect area{0, 0, 400, 300};
	filer.UpdateLayout(area, nullptr);

	auto middleClick = [&filer, area](ui::Index row) {
		const auto rect = filer.RowRect(row, area, nullptr);
		SDL_Event event{};
		event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
		event.button.button = SDL_BUTTON_MIDDLE;
		event.button.clicks = 1;
		event.button.x = ui::ToFloat(rect.rect.x + rect.rect.w / 2);
		event.button.y = ui::ToFloat(rect.rect.y + rect.rect.h / 2);
		return filer.HandleEventWithResult(event, area, nullptr);
	};

	std::optional<ui::Index> fileRow;
	std::optional<ui::Index> directoryRow;
	for (ui::Index row = 0; row < filer.Model().rowCount(); ++row)
	{
		const auto *entry = filer.Model().entryAt(row);
		if (!entry) continue;
		if (entry->path == filePath) fileRow = row;
		if (entry->path == directoryPath) directoryRow = row;
	}

	REQUIRE(fileRow);
	const auto fileResult = middleClick(*fileRow);
	CHECK(fileResult.handled);
	CHECK(fileResult.request == Filer::Request::OpenFileInNewTab);
	CHECK(fileResult.path == filePath);

	REQUIRE(directoryRow);
	const auto directoryResult = middleClick(*directoryRow);
	CHECK(directoryResult.handled);
	CHECK(directoryResult.request == Filer::Request::OpenDirectoryInNewTab);
	CHECK(directoryResult.path == directoryPath);
}

TEST_CASE("Filer: ダブルクリックは修飾キーがあっても開く")
{
	TempDir temp;
	const auto filePath = temp.path() / "a.txt";
	const auto directoryPath = temp.path() / "folder";
	WriteFile(filePath, "");
	std::filesystem::create_directories(directoryPath);

	Filer filer;
	REQUIRE(filer.Model().open(temp.path()));
	const SDL3::Rect area{0, 0, 400, 300};
	filer.UpdateLayout(area, nullptr);

	auto doubleClick = [&filer, area](ui::Index row, SDL_Keymod mod) {
		const auto rect = filer.RowRect(row, area, nullptr);
		SDL_Event event{};
		event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
		event.button.button = SDL_BUTTON_LEFT;
		event.button.clicks = 2;
		event.button.x = ui::ToFloat(rect.rect.x + rect.rect.w / 2);
		event.button.y = ui::ToFloat(rect.rect.y + rect.rect.h / 2);
		SDL_SetModState(mod);
		return filer.HandleEventWithResult(event, area, nullptr);
	};

	std::optional<ui::Index> fileRow;
	std::optional<ui::Index> directoryRow;
	for (ui::Index row = 0; row < filer.Model().rowCount(); ++row)
	{
		const auto *entry = filer.Model().entryAt(row);
		if (!entry) continue;
		if (entry->path == filePath) fileRow = row;
		if (entry->path == directoryPath) directoryRow = row;
	}

	REQUIRE(fileRow);
	// Ctrl+ダブルクリックでもファイルは新しいタブで開く。
	const auto ctrlFile = doubleClick(*fileRow, SDL_KMOD_CTRL);
	CHECK(ctrlFile.handled);
	CHECK(ctrlFile.request == Filer::Request::OpenFileInNewTab);
	CHECK(ctrlFile.path == filePath);

	REQUIRE(directoryRow);
	// Ctrl+ダブルクリックはフォルダーを新しいタブで開く。
	const auto ctrlDirectory = doubleClick(*directoryRow, SDL_KMOD_CTRL);
	CHECK(ctrlDirectory.handled);
	CHECK(ctrlDirectory.request == Filer::Request::OpenDirectoryInNewTab);
	CHECK(ctrlDirectory.path == directoryPath);

	// Shift+ダブルクリックは選択操作に吸収されず、反対側のパネルで開く。
	const auto shiftDirectory = doubleClick(*directoryRow, SDL_KMOD_SHIFT);
	CHECK(shiftDirectory.handled);
	CHECK(shiftDirectory.request == Filer::Request::OpenDirectoryInOppositePanel);
	CHECK(shiftDirectory.path == directoryPath);
	CHECK(filer.Model().current() == temp.path());

	const auto shiftFile = doubleClick(*fileRow, SDL_KMOD_SHIFT);
	CHECK(shiftFile.handled);
	CHECK(shiftFile.request == Filer::Request::OpenFileInOppositePanel);
	CHECK(shiftFile.path == filePath);

	SDL_SetModState(SDL_KMOD_NONE);
}

TEST_CASE("Filer: 親行(..)も修飾キー付きで別タブ・反対側パネルに開ける")
{
	TempDir temp;
	const auto sub = temp.path() / "sub";
	std::filesystem::create_directories(sub);

	Filer filer;
	REQUIRE(filer.Model().open(sub));
	const SDL3::Rect area{0, 0, 400, 300};
	filer.UpdateLayout(area, nullptr);
	REQUIRE(filer.Model().isParentRow(0));

	auto doubleClick = [&filer, area](SDL_Keymod mod) {
		const auto rect = filer.RowRect(0, area, nullptr);
		SDL_Event event{};
		event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
		event.button.button = SDL_BUTTON_LEFT;
		event.button.clicks = 2;
		event.button.x = ui::ToFloat(rect.rect.x + rect.rect.w / 2);
		event.button.y = ui::ToFloat(rect.rect.y + rect.rect.h / 2);
		SDL_SetModState(mod);
		return filer.HandleEventWithResult(event, area, nullptr);
	};

	const auto ctrlDouble = doubleClick(SDL_KMOD_CTRL);
	CHECK(ctrlDouble.handled);
	CHECK(ctrlDouble.request == Filer::Request::OpenDirectoryInNewTab);
	CHECK(ctrlDouble.path == temp.path());

	const auto shiftDouble = doubleClick(SDL_KMOD_SHIFT);
	CHECK(shiftDouble.handled);
	CHECK(shiftDouble.request == Filer::Request::OpenDirectoryInOppositePanel);
	CHECK(shiftDouble.path == temp.path());

	SDL_SetModState(SDL_KMOD_NONE);
	filer.Model().setCursor(0);
	const auto ctrlEnter = filer.PerformAction(Action::ActivateInNewTab);
	CHECK(ctrlEnter.handled);
	CHECK(ctrlEnter.request == Filer::Request::OpenDirectoryInNewTab);
	CHECK(ctrlEnter.path == temp.path());

	filer.Model().setCursor(0);
	const auto shiftEnter = filer.PerformAction(Action::ActivateInOppositePanel);
	CHECK(shiftEnter.handled);
	CHECK(shiftEnter.request == Filer::Request::OpenDirectoryInOppositePanel);
	CHECK(shiftEnter.path == temp.path());
	CHECK(filer.Model().current() == sub);

	// 修飾キーなしのダブルクリックは従来どおり親へ移動する。
	const auto plainDouble = doubleClick(SDL_KMOD_NONE);
	CHECK(plainDouble.handled);
	CHECK(plainDouble.request == Filer::Request::None);
	CHECK(filer.Model().current() == temp.path());
}

TEST_CASE("Filer filter: Ctrl+F enters a text-input context")
{
	SDL_KeyboardEvent key{};
	key.key = SDLK_F;
	key.mod = SDL_KMOD_CTRL;
	CHECK(ResolveKeyAction(key, ActionContext::Filer) == Action::Filter);
	CHECK(ResolveKeyAction(key, ActionContext::FilerFilter) == Action::Filter);

	Tab tab;
	CHECK(tab.Context() == ActionContext::Filer);
	CHECK_FALSE(tab.AcceptsTextInput());
	CHECK(tab.PerformAction(Action::Filter).handled);
	CHECK(tab.Context() == ActionContext::FilerFilter);
	CHECK(tab.AcceptsTextInput());
}

TEST_CASE("DirectoryModel: 全選択・解除・範囲選択")
{
	TempDir temp;
	const auto root = temp.path();
	WriteFile(root / "a.txt", "1");
	WriteFile(root / "b.txt", "2");
	WriteFile(root / "c.txt", "3");
	WriteFile(root / "d.txt", "4");

	DirectoryModel model;
	REQUIRE(model.open(root));
	REQUIRE(model.rowCount() == 5); // 親行 + a,b,c,d

	model.selectAll();
	for (std::size_t row = 1; row < model.rowCount(); ++row) CHECK(model.isSelected(row));
	CHECK_FALSE(model.isSelected(0)); // 親行は選択しない

	model.clearSelection();
	for (std::size_t row = 0; row < model.rowCount(); ++row) CHECK_FALSE(model.isSelected(row));

	// カーソルが範囲選択の起点になる。
	model.setCursor(2);   // b
	model.selectRange(4); // b..d
	CHECK_FALSE(model.isSelected(1));
	CHECK(model.isSelected(2));
	CHECK(model.isSelected(3));
	CHECK(model.isSelected(4));
	CHECK(model.cursor() == 4);

	// 起点は保つので、Shift+クリックを繰り返すと範囲を調整できる。
	model.selectRange(1); // a..b
	CHECK(model.isSelected(1));
	CHECK(model.isSelected(2));
	CHECK_FALSE(model.isSelected(3));
	CHECK_FALSE(model.isSelected(4));
	CHECK(model.cursor() == 1);

	// additive なら既存の選択を残して範囲を追加する。
	model.selectRange(4, true);
	for (std::size_t row = 1; row < model.rowCount(); ++row) CHECK(model.isSelected(row));

	// 通常の選択切り替えでは起点がその行へ移る。
	model.toggleSelection(3); // c を外す
	CHECK_FALSE(model.isSelected(3));
	model.selectRange(1); // c を起点に a..c
	CHECK(model.isSelected(1));
	CHECK(model.isSelected(2));
	CHECK(model.isSelected(3));
	CHECK_FALSE(model.isSelected(4));
}

TEST_CASE("Filer: Ctrl+クリック・Shift+クリックで選択と範囲選択")
{
	TempDir temp;
	const auto root = temp.path();
	WriteFile(root / "a.txt", "1");
	WriteFile(root / "b.txt", "2");
	WriteFile(root / "c.txt", "3");

	Filer filer;
	REQUIRE(filer.Model().open(root));
	const SDL3::Rect area{0, 0, 400, 300};
	filer.UpdateLayout(area, nullptr);

	auto click = [&](ui::Index row, SDL_Keymod mod) {
		const auto rect = filer.RowRect(row, area, nullptr);
		SDL_Event event{};
		event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
		event.button.button = SDL_BUTTON_LEFT;
		event.button.clicks = 1;
		event.button.x = ui::ToFloat(rect.rect.x + rect.rect.w / 2);
		event.button.y = ui::ToFloat(rect.rect.y + rect.rect.h / 2);
		SDL_SetModState(mod);
		return filer.HandleEventWithResult(event, area, nullptr);
	};

	click(1, SDL_KMOD_NONE); // 起点を a に置く
	const auto ctrlClick = click(3, SDL_KMOD_CTRL);
	CHECK(ctrlClick.handled);
	CHECK(ctrlClick.dragPaths.empty());
	CHECK(filer.Model().isSelected(3));
	CHECK(filer.Model().cursor() == 3);

	click(3, SDL_KMOD_CTRL); // 同じ行をもう一度押すと解除
	CHECK_FALSE(filer.Model().isSelected(3));

	click(1, SDL_KMOD_NONE); // 起点を a に戻す
	const auto shiftClick = click(3, SDL_KMOD_SHIFT);
	CHECK(shiftClick.handled);
	CHECK(shiftClick.dragPaths.empty());
	CHECK(filer.Model().isSelected(1));
	CHECK(filer.Model().isSelected(2));
	CHECK(filer.Model().isSelected(3));
	CHECK(filer.Model().cursor() == 3);

	// 起点は a のままなので範囲を b までに縮められる。
	click(2, SDL_KMOD_SHIFT);
	CHECK(filer.Model().isSelected(1));
	CHECK(filer.Model().isSelected(2));
	CHECK_FALSE(filer.Model().isSelected(3));

	// Ctrl+Shift+クリックは既存の選択に範囲を追加する。
	click(3, static_cast<SDL_Keymod>(SDL_KMOD_CTRL | SDL_KMOD_SHIFT));
	CHECK(filer.Model().isSelected(1));
	CHECK(filer.Model().isSelected(2));
	CHECK(filer.Model().isSelected(3));
}

TEST_CASE("Filer: Ctrl+A で全選択、Esc で選択解除")
{
	TempDir temp;
	const auto root = temp.path();
	WriteFile(root / "a.txt", "1");
	WriteFile(root / "b.txt", "2");

	SDL_KeyboardEvent selectAll{};
	selectAll.key = SDLK_A;
	selectAll.mod = SDL_KMOD_CTRL;
	CHECK(ResolveKeyAction(selectAll, ActionContext::Filer) == Action::SelectAll);

	SDL_KeyboardEvent escape{};
	escape.key = SDLK_ESCAPE;
	CHECK(ResolveKeyAction(escape, ActionContext::Filer) == Action::ClearSelection);
	CHECK_FALSE(ResolveKeyAction(escape, ActionContext::FilerFilter).has_value());

	Filer filer;
	REQUIRE(filer.Model().open(root));
	CHECK(filer.PerformAction(Action::SelectAll).handled);
	for (std::size_t row = 1; row < filer.Model().rowCount(); ++row) CHECK(filer.Model().isSelected(row));
	CHECK(filer.PerformAction(Action::ClearSelection).handled);
	for (std::size_t row = 0; row < filer.Model().rowCount(); ++row) CHECK_FALSE(filer.Model().isSelected(row));
}

TEST_CASE("Filer: PageUp/PageDown moves the cursor by the visible page")
{
	TempDir temp;
	for (int i = 0; i < 30; ++i) WriteFile(temp.path() / ("file" + std::to_string(i) + ".txt"), "");

	Filer filer;
	REQUIRE(filer.Model().open(temp.path()));

	SDL_KeyboardEvent pageUp{};
	pageUp.key = SDLK_PAGEUP;
	CHECK(ResolveKeyAction(pageUp, ActionContext::Filer) == Action::MovePageUp);
	SDL_KeyboardEvent pageDown{};
	pageDown.key = SDLK_PAGEDOWN;
	CHECK(ResolveKeyAction(pageDown, ActionContext::Filer) == Action::MovePageDown);

	const auto &cfg = config::Current();
	const int lineHeight = config::LineHeight(nullptr, cfg.lineGap, cfg.minLineHeight, cfg.fallbackLineHeight);
	const auto pageRows = ui::CountRows(100 - lineHeight - cfg.filerHeaderExtra, lineHeight);
	REQUIRE(pageRows > 0);
	filer.UpdateLayout({0, 0, 400, 100}, nullptr);

	filer.Model().setCursor(pageRows * 2 + 1);
	REQUIRE(filer.PerformAction(Action::MovePageUp).handled);
	CHECK(filer.Model().cursor() == pageRows + 1);
	REQUIRE(filer.PerformAction(Action::MovePageDown).handled);
	CHECK(filer.Model().cursor() == pageRows * 2 + 1);

	filer.Model().setCursor(1);
	filer.PerformAction(Action::MovePageUp);
	CHECK(filer.Model().cursor() == 0);
	filer.Model().setCursor(filer.Model().rowCount() - 2);
	filer.PerformAction(Action::MovePageDown);
	CHECK(filer.Model().cursor() == filer.Model().rowCount() - 1);
}
