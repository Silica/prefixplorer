#include "app_menu.h"

#include "settings.h"

#include <filesystem>
#include <system_error>
#include <utility>
#include <vector>

#include "SDL3-wrapper/SDL3.h"
#include "dialog.h"
#include "file_kind.h"
#include "file_operations.h"
#include "image_preview.h"
#include "path_util.h"
#include "text_editor.h"
#include "ui_types.h"

Filer *AppMenu::FilerAt(PanelId id, ui::Index tabIndex)
{
	auto &tabs = host_.PanelAt(id).Tabs();
	if (tabIndex >= tabs.size()) return nullptr;
	auto &tab = tabs[tabIndex];
	return tab.IsFiler() ? &tab.FilerContent() : nullptr;
}

fs::path AppMenu::DirectoryOf(const Tab &tab) const
{
	if (tab.IsFiler()) return tab.FilerContent().Model().current();
	if (tab.IsTextEditor())
	{
		const auto &path = tab.EditorContent().Path();
		return path.empty() ? path : path.parent_path();
	}
	if (tab.IsImagePreview())
	{
		const auto &path = tab.PreviewContent().Path();
		return path.empty() ? path : path.parent_path();
	}
	if (tab.IsCommandPrompt()) return tab.PromptContent().Directory();
	std::error_code ec;
	const auto cwd = fs::current_path(ec);
	return ec ? fs::path{} : cwd;
}

fs::path AppMenu::CurrentDir(PanelId id) const
{
	const auto &p = host_.PanelAt(id);
	return DirectoryOf(p.Tabs()[p.FocusedIndex()]);
}

void AppMenu::AddEditorMenuItems(ContextMenu::Items &items, TextEditor &editor)
{
	items.push_back(ContextMenu::Item::Separator());
	items.push_back(ContextMenu::Item::Entry("保存 (Ctrl+S)", [this, &editor] { host_.SaveEditor(editor); }));
	items.push_back(ContextMenu::Item::Entry("元に戻す (Ctrl+Z)", [&editor] { editor.Undo(); }, editor.CanUndo()));
	items.push_back(ContextMenu::Item::Entry("やり直し (Ctrl+Y)", [&editor] { editor.Redo(); }, editor.CanRedo()));
	items.push_back(ContextMenu::Item::Separator());
	items.push_back(ContextMenu::Item::Entry("切り取り (Ctrl+X)", [&editor] { editor.Cut(); }));
	items.push_back(ContextMenu::Item::Entry("コピー (Ctrl+C)", [&editor] { editor.Copy(); }));
	items.push_back(ContextMenu::Item::Entry("貼り付け (Ctrl+V)", [&editor] { editor.Paste(); }));
	items.push_back(ContextMenu::Item::Entry("すべて選択 (Ctrl+A)", [&editor] { editor.SelectAllText(); }));
	items.push_back(ContextMenu::Item::Entry("検索 (Ctrl+F)", [&editor] { editor.OpenFind(); }));
}

void AppMenu::AddImageMenuItems(ContextMenu::Items &items, ImagePreview &preview)
{
	items.push_back(ContextMenu::Item::Separator());
	items.push_back(ContextMenu::Item::Entry("拡大 (+ / ホイール上)", [&preview] { preview.ZoomIn(); }));
	items.push_back(ContextMenu::Item::Entry("縮小 (- / ホイール下)", [&preview] { preview.ZoomOut(); }));
	items.push_back(ContextMenu::Item::Entry("原寸 (0)", [&preview] { preview.ShowOriginalSize(); }));
	items.push_back(ContextMenu::Item::Entry("ウインドウに合わせる (F)", [&preview] { preview.FitToWindow(); }));
}

void AppMenu::ShowFilerMenu(PanelId id, const Filer::EventResult &result)
{
	const auto tabIndex = host_.PanelAt(id).FocusedIndex();
	const fs::path path = result.path;
	Filer *filer = FilerAt(id, tabIndex);
	bool directory = false;
	if (result.onEntry)
	{
		std::error_code ec;
		directory = fs::is_directory(path, ec);
	}

	ContextMenu::Items items;
	if (!result.onEntry || directory)
	{
		items.push_back(ContextMenu::Item::Entry("新しいタブで開く", [this, id, path] {
			host_.PanelAt(id).OpenDirectoryInNewTab(path);
			host_.SetFocus(id);
		}));
		{
			const auto target = (id == PanelId::Left)    ? PanelId::Right
								: (id == PanelId::Right) ? PanelId::Left
														 : host_.ActiveFilerPanel();
			const char *label2 = (id == PanelId::Bottom) ? "左右パネルで開く" : "反対のパネルで開く";
			items.push_back(ContextMenu::Item::Entry(label2, [this, target, path] {
				host_.PanelAt(target).OpenDirectoryInNewTab(path);
				host_.SetFocus(target);
			}));
		}
	}
	else
	{
		const auto target = (id == PanelId::Left)    ? PanelId::Right
							: (id == PanelId::Right) ? PanelId::Left
													 : host_.ActiveFilerPanel();
		const char *label2 = (id == PanelId::Bottom) ? "左右パネルで開く" : "反対のパネルで開く";
		if (host_.IsRunnableFile(path))
		{
			items.push_back(ContextMenu::Item::Entry("実行", [this, id, path] { host_.OpenFileInPanel(id, path); }));
			if (GetRunnableFile(path) == RunnableFile::Batch)
			{
				const auto encoding = config::Current().textEncoding;
				const auto label = TextEncodingDisplayName(encoding) + "で編集";
				items.push_back(ContextMenu::Item::Entry(label, [this, id, path, encoding] {
					host_.OpenEditorInPanel(id, path, encoding);
					host_.SetFocus(id);
				}));
			}
		}
		else
		{
			const auto label = ImagePreview::IsSupported(path) ? "画像を表示" : "エディタで開く";
			items.push_back(ContextMenu::Item::Entry(label, [this, id, path] {
				host_.OpenFileInPanel(id, path);
				host_.SetFocus(id);
			}));
			items.push_back(ContextMenu::Item::Entry(label2, [this, target, path] {
				host_.OpenFileInPanel(target, path);
				host_.SetFocus(target);
			}));
		}
	}

	if (result.onEntry)
	{
		items.push_back(
			ContextMenu::Item::Entry("パスをコピー", [path] { SDL3::SDL::Clipboard::SetText(ToUtf8(path)); }));
		items.push_back(ContextMenu::Item::Entry("名前をコピー",
												 [path] { SDL3::SDL::Clipboard::SetText(ToUtf8(path.filename())); }));
	}
	items.push_back(ContextMenu::Item::Separator());

	const fs::path targetDir = (result.onEntry && directory) ? path : CurrentDir(id);
	if (filer && filer->Model().error().empty())
	{
		items.push_back(
			ContextMenu::Item::Entry("新しいファイル", [this, id, targetDir] { ShowCreateFileDialog(id, targetDir); }));
		items.push_back(ContextMenu::Item::Entry("新しいフォルダー",
												 [this, id, targetDir] { ShowCreateFolderDialog(id, targetDir); }));
	}
	if (result.onEntry)
	{
		items.push_back(ContextMenu::Item::Entry("名前の変更 (F2)", [this, id, path] { ShowRenameDialog(id, path); }));
		items.push_back(ContextMenu::Item::Entry("削除", [this, id, path] { ShowDeleteDialog(id, path); }));
	}
	items.push_back(ContextMenu::Item::Separator());

	items.push_back(ContextMenu::Item::Entry(
		"親ディレクトリへ",
		[this, id, tabIndex] {
			if (auto *target = FilerAt(id, tabIndex)) target->Model().goParent();
		},
		filer && filer->Model().hasParent()));
	items.push_back(ContextMenu::Item::Entry("再読み込み", [this, id, tabIndex] {
		if (auto *target = FilerAt(id, tabIndex)) target->Model().refresh();
	}));

	if (filer)
	{
		const bool showHidden = filer->Model().showHidden();
		items.push_back(ContextMenu::Item::Separator());
		items.push_back(ContextMenu::Item::Entry(showHidden ? "隠しファイルを隠す" : "隠しファイルを表示",
												 [this, id, tabIndex, showHidden] {
													 if (auto *target = FilerAt(id, tabIndex))
														 target->Model().setShowHidden(!showHidden);
												 }));
	}
	// フォルダーを右クリックしたときはその中を、それ以外は表示中の
	// ディレクトリを新しいプロンプトのカレントディレクトリにする。
	const fs::path promptDir = (result.onEntry && directory) ? path : CurrentDir(id);
	items.push_back(ContextMenu::Item::Entry("コマンドプロンプトを開く", [this, id, promptDir] {
		host_.PanelAt(id).OpenCommandPromptTab(promptDir);
		host_.SyncTextInput();
	}));

	host_.Menu().Open(result.menuAt, host_.Viewport(), host_.Font(), std::move(items));
}

void AppMenu::ShowTabMenu(PanelId id, std::optional<ui::Index> tab, const SDL3::Point &at)
{
	auto &p = host_.PanelAt(id);
	const ui::Index count = p.Tabs().size();
	if (count == 0) return;
	ui::Index keep = p.FocusedIndex();
	if (keep >= count) keep = 0;
	if (tab && *tab < count) keep = *tab;
	auto &selected = p.Tabs()[keep];
	// フォーカス中のタブではなく、右クリックしたタブの位置を基準にする。
	const fs::path dir = DirectoryOf(selected);
	fs::path tabPath;
	if (selected.IsFiler()) tabPath = selected.FilerContent().Model().current();
	else if (selected.IsTextEditor()) tabPath = selected.EditorContent().Path();
	else if (selected.IsImagePreview()) tabPath = selected.PreviewContent().Path();

	ContextMenu::Items items;
	items.push_back(ContextMenu::Item::Entry(host_.IsPanelMaximized(id) ? "最大化を解除 (F11)" : "パネルを最大化 (F11)",
											 [this, id] { host_.TogglePanelMaximized(id); }));
	items.push_back(ContextMenu::Item::Separator());
	items.push_back(ContextMenu::Item::Entry("新しいタブ", [this, id, dir] {
		host_.PanelAt(id).OpenDirectoryInNewTab(dir);
		host_.SyncTextInput();
	}));
	items.push_back(ContextMenu::Item::Entry("コマンドプロンプトタブ", [this, id, dir] {
		host_.PanelAt(id).OpenCommandPromptTab(dir);
		host_.SyncTextInput();
	}));
	if (!tabPath.empty())
	{
		items.push_back(ContextMenu::Item::Entry("タブのパスをコピー",
												 [tabPath] { SDL3::SDL::Clipboard::SetText(ToUtf8(tabPath)); }));
	}
	if (selected.IsTextEditor() && selected.EditorContent().IsLoaded())
		AddEditorMenuItems(items, selected.EditorContent());
	if (selected.IsImagePreview()) AddImageMenuItems(items, selected.PreviewContent());
	items.push_back(ContextMenu::Item::Separator());
	{
		items.push_back(
			ContextMenu::Item::Entry("このタブを閉じる", [this, id, keep] { host_.RequestCloseTab(id, keep); }));
		if (count > 1)
		{
			items.push_back(ContextMenu::Item::Entry("ほかのタブを閉じる", [this, id, keep, count] {
				std::vector<ui::Index> targets;
				for (ui::Index i = 0; i < count; ++i)
					if (i != keep) targets.push_back(i);
				host_.RequestCloseTabs(id, std::move(targets));
			}));
			if (tab && keep + 1 < count)
			{
				items.push_back(ContextMenu::Item::Entry("右側のタブを閉じる", [this, id, keep, count] {
					std::vector<ui::Index> targets;
					for (ui::Index i = keep + 1; i < count; ++i) targets.push_back(i);
					host_.RequestCloseTabs(id, std::move(targets));
				}));
			}
		}
	}
	host_.Menu().Open(at, host_.Viewport(), host_.Font(), std::move(items));
}

void AppMenu::ShowPanelMenu(PanelId id, const SDL3::Point &at, std::optional<std::string> outputLine)
{
	auto &p = host_.PanelAt(id);
	auto &tab = p.Current();
	const fs::path dir = CurrentDir(id);
	fs::path path = dir;
	if (tab.IsTextEditor()) path = tab.EditorContent().Path();
	else if (tab.IsImagePreview()) path = tab.PreviewContent().Path();

	ContextMenu::Items items;
	items.push_back(ContextMenu::Item::Entry(host_.IsPanelMaximized(id) ? "最大化を解除 (F11)" : "パネルを最大化 (F11)",
											 [this, id] { host_.TogglePanelMaximized(id); }));
	items.push_back(ContextMenu::Item::Separator());
	items.push_back(ContextMenu::Item::Entry(
		"パスをコピー", [path] { SDL3::SDL::Clipboard::SetText(ToUtf8(path)); }, !path.empty()));
	if (outputLine)
	{
		items.push_back(ContextMenu::Item::Entry(
			"この行をコピー", [line = std::move(*outputLine)] { SDL3::SDL::Clipboard::SetText(line); }));
	}
	items.push_back(ContextMenu::Item::Entry("新しいタブ", [this, id, dir] {
		host_.PanelAt(id).OpenDirectoryInNewTab(dir);
		host_.SyncTextInput();
	}));
	items.push_back(ContextMenu::Item::Entry("コマンドプロンプトタブ", [this, id, dir] {
		host_.PanelAt(id).OpenCommandPromptTab(dir);
		host_.SyncTextInput();
	}));
	if (tab.IsTextEditor() && tab.EditorContent().IsLoaded()) AddEditorMenuItems(items, tab.EditorContent());
	if (tab.IsImagePreview()) AddImageMenuItems(items, tab.PreviewContent());
	if (p.Tabs().size() > 1)
	{
		items.push_back(ContextMenu::Item::Entry("このタブを閉じる", [this, id] {
			auto &panel = host_.PanelAt(id);
			host_.RequestCloseTab(id, panel.FocusedIndex());
		}));
	}
	host_.Menu().Open(at, host_.Viewport(), host_.Font(), std::move(items));
}

void AppMenu::ShowCreateFileDialog(PanelId id, const std::filesystem::path &directory)
{
	const auto tabIndex = host_.PanelAt(id).FocusedIndex();
	host_.ModalDialog().OpenInput("新しいファイル", "ファイル名を入力してください。", "",
								  {Dialog::Button::Make(
									   "作成",
									   [this, id, tabIndex, directory] {
										   const auto name = host_.ModalDialog().InputText();
										   const auto op = file_ops::CreateFile(directory, name);
										   if (!op.ok)
										   {
											   host_.ModalDialog().Open(
												   "ファイル操作", op.error,
												   {Dialog::Button::Make("閉じる", {}, Dialog::ButtonKind::Cancel)},
												   host_.Viewport(), host_.Font());
											   return;
										   }
										   if (auto *target = FilerAt(id, tabIndex))
										   {
											   auto &model = target->Model();
											   model.refresh();
											   for (std::size_t row = 0; row < model.rowCount(); ++row)
												   if (model.nameAt(row) == name)
												   {
													   model.setCursor(row);
													   break;
												   }
										   }
									   },
									   Dialog::ButtonKind::Default),
								   Dialog::Button::Make("キャンセル", {}, Dialog::ButtonKind::Cancel)},
								  host_.Viewport(), host_.Font());
	host_.SyncTextInput();
}

void AppMenu::ShowCreateFolderDialog(PanelId id, const std::filesystem::path &directory)
{
	const auto tabIndex = host_.PanelAt(id).FocusedIndex();
	host_.ModalDialog().OpenInput("新しいフォルダー", "フォルダー名を入力してください。", "",
								  {Dialog::Button::Make(
									   "作成",
									   [this, id, tabIndex, directory] {
										   const auto name = host_.ModalDialog().InputText();
										   const auto op = file_ops::CreateDirectory(directory, name);
										   if (!op.ok)
										   {
											   host_.ModalDialog().Open(
												   "ファイル操作", op.error,
												   {Dialog::Button::Make("閉じる", {}, Dialog::ButtonKind::Cancel)},
												   host_.Viewport(), host_.Font());
											   return;
										   }
										   if (auto *target = FilerAt(id, tabIndex))
										   {
											   auto &model = target->Model();
											   model.refresh();
											   for (std::size_t row = 0; row < model.rowCount(); ++row)
												   if (model.nameAt(row) == name)
												   {
													   model.setCursor(row);
													   break;
												   }
										   }
									   },
									   Dialog::ButtonKind::Default),
								   Dialog::Button::Make("キャンセル", {}, Dialog::ButtonKind::Cancel)},
								  host_.Viewport(), host_.Font());
	host_.SyncTextInput();
}

void AppMenu::ShowRenameDialog(PanelId id, const std::filesystem::path &targetPath)
{
	const auto tabIndex = host_.PanelAt(id).FocusedIndex();
	const auto targetName = ToUtf8(targetPath.filename());
	host_.ModalDialog().OpenInput("名前の変更", "新しい名前を入力してください。", targetName,
								  {Dialog::Button::Make(
									   "変更",
									   [this, id, tabIndex, targetPath] {
										   const auto name = host_.ModalDialog().InputText();
										   const auto op = file_ops::Rename(targetPath, name);
										   if (!op.ok)
										   {
											   host_.ModalDialog().Open(
												   "ファイル操作", op.error,
												   {Dialog::Button::Make("閉じる", {}, Dialog::ButtonKind::Cancel)},
												   host_.Viewport(), host_.Font());
											   return;
										   }
										   if (auto *target = FilerAt(id, tabIndex))
										   {
											   auto &model = target->Model();
											   model.refresh();
											   for (std::size_t row = 0; row < model.rowCount(); ++row)
												   if (model.nameAt(row) == name)
												   {
													   model.setCursor(row);
													   break;
												   }
										   }
									   },
									   Dialog::ButtonKind::Default),
								   Dialog::Button::Make("キャンセル", {}, Dialog::ButtonKind::Cancel)},
								  host_.Viewport(), host_.Font());
	host_.SyncTextInput();
}

void AppMenu::ShowDeleteDialog(PanelId id, const std::filesystem::path &targetPath)
{
	const auto tabIndex = host_.PanelAt(id).FocusedIndex();
	const auto targetName = ToUtf8(targetPath.filename());
	std::error_code ec;
	const bool directory = fs::is_directory(targetPath, ec);
	std::string message =
		"次の" + std::string(directory ? "フォルダー" : "ファイル") + "を削除しますか？\n  " + targetName;
	if (directory) message += "\n\nフォルダー内の内容もすべて削除されます。";
	host_.ModalDialog().Open(
		"削除の確認", std::move(message),
		{Dialog::Button::Make("削除",
							  [this, id, tabIndex, targetPath] {
								  const auto op = file_ops::Remove(targetPath);
								  if (!op.ok)
								  {
									  host_.ModalDialog().Open(
										  "ファイル操作", op.error,
										  {Dialog::Button::Make("閉じる", {}, Dialog::ButtonKind::Cancel)},
										  host_.Viewport(), host_.Font());
								  }
								  if (auto *target = FilerAt(id, tabIndex)) target->Model().refresh();
							  }),
		 Dialog::Button::Make("キャンセル", {}, Dialog::ButtonKind::Cancel)},
		host_.Viewport(), host_.Font());
}
