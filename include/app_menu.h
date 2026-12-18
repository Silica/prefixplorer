#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "SDL3-wrapper/SDL3.h"
#include "SDL3-wrapper/SDL3_ttf.h"

#include "context_menu.h"
#include "filer.h"
#include "panel.h"
#include "path_util.h"
#include "ui_types.h"

class TextEditor;
class ImagePreview;
class Dialog;

// AppMenu が App に要求する操作だけを公開する境界。
// AppMenu は App の型も内部表現も知らず、このインターフェースにだけ依存する。
class AppMenuHost
{
  public:
	virtual ~AppMenuHost() = default;
	virtual Panel &PanelAt(PanelId id) = 0;
	virtual bool IsRunnableFile(const std::filesystem::path &path) const = 0;
	virtual void OpenFileInPanel(PanelId id, const std::filesystem::path &path) = 0;
	virtual void OpenEditorInPanel(PanelId id, const std::filesystem::path &path, TextEncoding encoding) = 0;
	virtual void SetFocus(PanelId id) = 0;
	virtual void SyncTextInput() = 0;
	virtual SDL3::Rect Viewport() const = 0;
	virtual SDL3::TTF::Font *Font() const = 0;
	virtual ContextMenu &Menu() = 0;
	virtual Dialog &ModalDialog() = 0;
	virtual void RequestCloseTab(PanelId id, ui::Index tabIndex) = 0;
	virtual void RequestCloseTabs(PanelId id, std::vector<ui::Index> tabIndices) = 0;
	virtual void SaveEditor(TextEditor &editor) = 0;
	virtual void TogglePanelMaximized(PanelId id) = 0;
	virtual bool IsPanelMaximized(PanelId id) const = 0;
	virtual PanelId ActiveFilerPanel() const = 0;
};

// 文脈メニューの項目構築。状態変更はすべてホストを通じて行う。
// 実装は app_menu.cpp。所有する側（App）は AppMenuHost を実装する。
class AppMenu
{
  public:
	explicit AppMenu(AppMenuHost &host) : host_(host) {}

	void ShowFilerMenu(PanelId id, const Filer::EventResult &result);
	void ShowTabMenu(PanelId id, std::optional<ui::Index> tab, const SDL3::Point &at);
	void ShowPanelMenu(PanelId id, const SDL3::Point &at, std::optional<std::string> outputLine = std::nullopt);

	void ShowCreateFileDialog(PanelId id, const std::filesystem::path &directory);
	void ShowCreateFolderDialog(PanelId id, const std::filesystem::path &directory);
	void ShowRenameDialog(PanelId id, const std::filesystem::path &target);
	void ShowDeleteDialog(PanelId id, const std::filesystem::path &target);

  private:
	Filer *FilerAt(PanelId id, ui::Index tabIndex);
	// タブが基準にするディレクトリ。パスを持たないタブはプロセスの
	// カレントディレクトリを返す。
	fs::path DirectoryOf(const Tab &tab) const;
	fs::path CurrentDir(PanelId id) const;
	void AddEditorMenuItems(ContextMenu::Items &items, TextEditor &editor);
	static void AddImageMenuItems(ContextMenu::Items &items, ImagePreview &preview);

	AppMenuHost &host_;
};
