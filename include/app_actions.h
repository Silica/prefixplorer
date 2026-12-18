#pragma once

#include <filesystem>
#include <string_view>

#include "SDL3-wrapper/SDL3_ttf.h"

#include "app_layout.h"
#include "app_menu.h"
#include "command_prompt.h"
#include "dialog.h"
#include "filer.h"
#include "panel.h"
#include "tab.h"
#include "text_editor.h"
#include "ui_types.h"

// App のアクション実行/結果適用をまとめる。
// 所有するのは App。ここはホスト経由で状態を操作し、入力解釈と副作用の振り分けを担う。
class AppActionsHost
{
  public:
	virtual ~AppActionsHost() = default;
	virtual Panel &PanelAt(PanelId id) = 0;
	virtual const Panel &PanelAt(PanelId id) const = 0;
	virtual PanelId FocusedPanel() const = 0;
	virtual PanelId ActiveFilerPanel() const = 0;
	virtual bool IsMaximized() const = 0;
	virtual void SetFocus(PanelId id) = 0;
	virtual void SyncTextInput() = 0;
	virtual void RequestQuit() = 0;
	virtual void RequestCloseTab(PanelId id, ui::Index tabIndex) = 0;
	virtual void TogglePanelMaximized(PanelId id) = 0;
	virtual void ToggleFullscreen() = 0;
	virtual void SaveEditor(TextEditor &editor) = 0;
	virtual void OpenEditorInPanel(PanelId id, const std::filesystem::path &path, TextEncoding encoding) = 0;
	virtual bool IsRunnableFile(const std::filesystem::path &path) const = 0;
	virtual void OpenSettings(PanelId promptPanel) = 0;
	virtual void ReloadSettings(PanelId promptPanel) = 0;
	virtual SDL3::Rect Viewport() const = 0;
	virtual AppLayout CurrentLayout() const = 0;
	virtual SDL3::TTF::Font *Font() const = 0;
	virtual Dialog &ModalDialog() = 0;
	virtual AppMenu &Menus() = 0;
};

class AppActions
{
  public:
	explicit AppActions(AppActionsHost &host) : host_(host) {}

	static bool RepeatsSafely(Action action);
	bool Perform(Action action);
	bool ApplyTabResult(PanelId id, const Tab::EventResult &result);
	void ApplyPromptResult(PanelId promptPanel, const CommandPrompt::EventResult &result);
	bool ApplyFilerResult(PanelId id, const Filer::EventResult &result);
	void OpenFileInPanel(PanelId id, const std::filesystem::path &path);
	std::filesystem::path CurrentDirectory(PanelId id) const;

  private:
	PanelId ResolvePanelTarget(std::string_view target) const;
	PanelId OppositeOrActiveFiler(PanelId id) const;
	static PanelId NextPanelId(PanelId id)
	{ return id == PanelId::Left ? PanelId::Right : id == PanelId::Right ? PanelId::Bottom : PanelId::Left; }
	static PanelId PreviousPanelId(PanelId id)
	{ return id == PanelId::Left ? PanelId::Bottom : id == PanelId::Bottom ? PanelId::Right : PanelId::Left; }

	// Action の振り分け先。
	bool HandleCloseTab(PanelId focused);
	bool HandleNewTab(PanelId focused);
	bool HandleToggleBottomPanel(PanelId focused);
	bool HandleSave(PanelId focused);
	bool PerformTabAction(PanelId focused, Action action);

	// CommandPrompt::Request ごとの処理。
	void HandlePromptOpenPath(const CommandPrompt::EventResult &result);
	void HandlePromptEditPath(const CommandPrompt::EventResult &result);
	void HandlePromptOpenSettings(PanelId promptPanel);
	void HandlePromptLoadSettings(PanelId promptPanel);
	void HandlePromptNewPromptTab(PanelId promptPanel, const CommandPrompt::EventResult &result);
	void HandlePromptCloseTab(PanelId promptPanel);

	// Filer::Request ごとの処理。
	bool HandleFilerShowContextMenu(PanelId id, const Filer::EventResult &result);
	bool HandleFilerNewFile(PanelId id, const Filer::EventResult &result);
	bool HandleFilerNewFolder(PanelId id, const Filer::EventResult &result);
	bool HandleFilerRename(PanelId id, const Filer::EventResult &result);
	bool HandleFilerDelete(PanelId id, const Filer::EventResult &result);
	void HandleFilerOpenDirectoryInNewTab(PanelId id, const Filer::EventResult &result);
	void HandleFilerOpenDirectoryInOppositePanel(PanelId id, const Filer::EventResult &result);
	void HandleFilerOpenFileInNewTab(PanelId id, const Filer::EventResult &result);
	void HandleFilerOpenFileInOppositePanel(PanelId id, const Filer::EventResult &result);

	AppActionsHost &host_;
};
