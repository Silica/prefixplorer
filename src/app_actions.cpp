#include "app_actions.h"

#include <system_error>

#include "file_kind.h"
#include "path_util.h"
#include "settings.h"

PanelId AppActions::ResolvePanelTarget(std::string_view target) const
{
	if (target == "l" || target == "1") return PanelId::Left;
	if (target == "r" || target == "2") return PanelId::Right;
	if (target == "b" || target == "3") return PanelId::Bottom;
	// active (default): Bottom からは最後に使ったファイラーパネルへ。
	if (host_.FocusedPanel() == PanelId::Bottom) return host_.ActiveFilerPanel();
	return host_.FocusedPanel();
}

PanelId AppActions::OppositeOrActiveFiler(PanelId id) const
{
	if (id == PanelId::Left) return PanelId::Right;
	if (id == PanelId::Right) return PanelId::Left;
	return host_.ActiveFilerPanel();
}

std::filesystem::path AppActions::CurrentDirectory(PanelId id) const
{
	const auto &tab = host_.PanelAt(id).Current();
	if (tab.IsFiler()) return tab.FilerContent().Model().current();
	if (tab.IsCommandPrompt()) return tab.PromptContent().Directory();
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
	return {};
}

bool AppActions::RepeatsSafely(Action action)
{
	switch (action)
	{
	case Action::MoveUp:
	case Action::MoveDown:
	case Action::MovePageUp:
	case Action::MovePageDown:
	case Action::NextTab:
	case Action::PreviousTab:
	case Action::NextPanel:
	case Action::PreviousPanel:
	case Action::FocusPanelLeft:
	case Action::FocusPanelRight:
	case Action::FocusPanelBottom:
	case Action::FocusLeft:
	case Action::FocusRight:
	case Action::ToggleBottomPanel:
	case Action::ScrollLeft:
	case Action::ScrollRight:
	case Action::ScrollUp:
	case Action::ScrollDown: return true;
	default: return false;
	}
}

bool AppActions::HandleCloseTab(PanelId focused)
{
	host_.RequestCloseTab(focused, host_.PanelAt(focused).FocusedIndex());
	return true;
}

bool AppActions::HandleNewTab(PanelId focused)
{
	auto &panel = host_.PanelAt(focused);
	const auto dir = CurrentDirectory(focused);
	if (focused == PanelId::Bottom || panel.Current().IsCommandPrompt()) panel.OpenCommandPromptTab(dir);
	else panel.OpenDirectoryInNewTab(dir);
	host_.SyncTextInput();
	return true;
}

bool AppActions::HandleToggleBottomPanel(PanelId focused)
{
	// エディタは Tab をインデント入力に使う。内容側へフォールバックさせる。
	if (host_.PanelAt(focused).Current().UsesTabForIndent()) return false;
	host_.SetFocus(focused == PanelId::Bottom ? host_.ActiveFilerPanel() : PanelId::Bottom);
	return true;
}

bool AppActions::HandleSave(PanelId focused)
{
	auto &tab = host_.PanelAt(focused).Current();
	if (!tab.IsTextEditor()) return false;
	host_.SaveEditor(tab.EditorContent());
	return true;
}

bool AppActions::PerformTabAction(PanelId focused, Action action)
{
	const auto result = host_.PanelAt(focused).Current().PerformAction(action);
	const bool consumed = ApplyTabResult(focused, result);
	host_.SyncTextInput();
	return consumed;
}

bool AppActions::Perform(Action action)
{
	const PanelId focused = host_.FocusedPanel();
	switch (action)
	{
	case Action::Quit: host_.RequestQuit(); return true;
	case Action::CloseTab: return HandleCloseTab(focused);
	case Action::NewTab: return HandleNewTab(focused);
	case Action::NextTab:
		host_.PanelAt(focused).FocusNext();
		host_.SyncTextInput();
		return true;
	case Action::PreviousTab:
		host_.PanelAt(focused).FocusPrevious();
		host_.SyncTextInput();
		return true;
	case Action::NextPanel: host_.SetFocus(NextPanelId(focused)); return true;
	case Action::PreviousPanel: host_.SetFocus(PreviousPanelId(focused)); return true;
	case Action::FocusPanelLeft: host_.SetFocus(PanelId::Left); return true;
	case Action::FocusPanelRight: host_.SetFocus(PanelId::Right); return true;
	case Action::FocusPanelBottom: host_.SetFocus(PanelId::Bottom); return true;
	case Action::FocusLeft:
		// 最大化中はほかのパネルが見えていないため、矢印での移動は行わない。
		if (host_.IsMaximized()) return true;
		host_.SetFocus(PanelId::Left);
		return true;
	case Action::FocusRight:
		if (host_.IsMaximized()) return true;
		host_.SetFocus(PanelId::Right);
		return true;
	case Action::ToggleBottomPanel: return HandleToggleBottomPanel(focused);
	case Action::TogglePanelMaximized: host_.TogglePanelMaximized(focused); return true;
	case Action::ToggleFullscreen: host_.ToggleFullscreen(); return true;
	case Action::Save:
		if (HandleSave(focused)) return true;
		break;
	default: break;
	}

	return PerformTabAction(focused, action);
}

void AppActions::ApplyPromptResult(PanelId promptPanel, const CommandPrompt::EventResult &result)
{
	if (!result.handled) return;
	switch (result.request)
	{
	case CommandPrompt::Request::None: break;
	case CommandPrompt::Request::OpenPath: HandlePromptOpenPath(result); break;
	case CommandPrompt::Request::EditPath: HandlePromptEditPath(result); break;
	case CommandPrompt::Request::OpenSettings: HandlePromptOpenSettings(promptPanel); break;
	case CommandPrompt::Request::LoadSettings: HandlePromptLoadSettings(promptPanel); break;
	case CommandPrompt::Request::NewPromptTab: HandlePromptNewPromptTab(promptPanel, result); break;
	case CommandPrompt::Request::CloseTab: HandlePromptCloseTab(promptPanel); break;
	}
}

void AppActions::HandlePromptOpenPath(const CommandPrompt::EventResult &result)
{
	const auto target = ResolvePanelTarget(result.panelTarget);
	std::error_code ec;
	if (std::filesystem::is_directory(result.path, ec))
	{
		host_.PanelAt(target).OpenDirectoryInNewTab(result.path);
		host_.SetFocus(target);
	}
	else
	{
		OpenFileInPanel(target, result.path);
		if (!host_.IsRunnableFile(result.path)) host_.SetFocus(target);
	}
}

void AppActions::HandlePromptEditPath(const CommandPrompt::EventResult &result)
{
	const auto target = ResolvePanelTarget(result.panelTarget);
	host_.OpenEditorInPanel(target, result.path, result.encoding);
	host_.SetFocus(target);
}

void AppActions::HandlePromptOpenSettings(PanelId promptPanel) { host_.OpenSettings(promptPanel); }

void AppActions::HandlePromptLoadSettings(PanelId promptPanel) { host_.ReloadSettings(promptPanel); }

void AppActions::HandlePromptNewPromptTab(PanelId promptPanel, const CommandPrompt::EventResult &result)
{
	const auto target = result.panelTarget == "current" ? promptPanel : ResolvePanelTarget(result.panelTarget);
	host_.PanelAt(target).OpenCommandPromptTab(result.path);
	host_.SetFocus(target);
	host_.SyncTextInput();
}

void AppActions::HandlePromptCloseTab(PanelId promptPanel)
{ host_.RequestCloseTab(promptPanel, host_.PanelAt(promptPanel).FocusedIndex()); }

bool AppActions::ApplyFilerResult(PanelId id, const Filer::EventResult &result)
{
	switch (result.request)
	{
	case Filer::Request::None: return false;
	case Filer::Request::ShowContextMenu: return HandleFilerShowContextMenu(id, result);
	case Filer::Request::NewFile: return HandleFilerNewFile(id, result);
	case Filer::Request::NewFolder: return HandleFilerNewFolder(id, result);
	case Filer::Request::Rename: return HandleFilerRename(id, result);
	case Filer::Request::Delete: return HandleFilerDelete(id, result);
	case Filer::Request::OpenDirectoryInNewTab: HandleFilerOpenDirectoryInNewTab(id, result); return false;
	case Filer::Request::OpenDirectoryInOppositePanel:
		HandleFilerOpenDirectoryInOppositePanel(id, result);
		return false;
	case Filer::Request::OpenFileInNewTab: HandleFilerOpenFileInNewTab(id, result); return false;
	case Filer::Request::OpenFileInOppositePanel: HandleFilerOpenFileInOppositePanel(id, result); return false;
	}
	return false;
}

bool AppActions::HandleFilerShowContextMenu(PanelId id, const Filer::EventResult &result)
{
	auto menuResult = result;
	if (menuResult.positionAtCursor)
	{
		const auto layout = host_.CurrentLayout();
		const auto area = layout.ContentArea(layout.PanelArea(id));
		auto &tab = host_.PanelAt(id).Current();
		if (tab.IsFiler())
		{
			auto &filer = tab.FilerContent();
			filer.UpdateLayout(area, host_.Font());
			const auto row = filer.Model().cursor();
			const auto rowRect = filer.RowRect(row, area, host_.Font());
			menuResult.menuAt = SDL3::Point{rowRect.rect.x + 20, rowRect.rect.y + rowRect.rect.h / 2};
		}
	}
	host_.Menus().ShowFilerMenu(id, menuResult);
	return true;
}

bool AppActions::HandleFilerNewFile(PanelId id, const Filer::EventResult &result)
{
	host_.Menus().ShowCreateFileDialog(id, result.path);
	return true;
}

bool AppActions::HandleFilerNewFolder(PanelId id, const Filer::EventResult &result)
{
	host_.Menus().ShowCreateFolderDialog(id, result.path);
	return true;
}

bool AppActions::HandleFilerRename(PanelId id, const Filer::EventResult &result)
{
	host_.Menus().ShowRenameDialog(id, result.path);
	return true;
}

bool AppActions::HandleFilerDelete(PanelId id, const Filer::EventResult &result)
{
	host_.Menus().ShowDeleteDialog(id, result.path);
	return true;
}

void AppActions::HandleFilerOpenDirectoryInNewTab(PanelId id, const Filer::EventResult &result)
{ host_.PanelAt(id).OpenDirectoryInNewTab(result.path); }

void AppActions::HandleFilerOpenDirectoryInOppositePanel(PanelId id, const Filer::EventResult &result)
{
	const auto target = OppositeOrActiveFiler(id);
	host_.PanelAt(target).OpenDirectoryInNewTab(result.path);
	host_.SetFocus(target);
}

void AppActions::HandleFilerOpenFileInNewTab(PanelId id, const Filer::EventResult &result)
{ OpenFileInPanel(id, result.path); }

void AppActions::HandleFilerOpenFileInOppositePanel(PanelId id, const Filer::EventResult &result)
{
	const auto target = OppositeOrActiveFiler(id);
	OpenFileInPanel(target, result.path);
	if (!host_.IsRunnableFile(result.path)) host_.SetFocus(target);
}

bool AppActions::ApplyTabResult(PanelId id, const Tab::EventResult &result)
{
	bool consumed = result.handled;
	if (result.filer && ApplyFilerResult(id, *result.filer)) consumed = true;
	if (result.prompt) ApplyPromptResult(id, *result.prompt);
	return consumed;
}

void AppActions::OpenFileInPanel(PanelId id, const std::filesystem::path &path)
{
	switch (GetRunnableFile(path))
	{
	case RunnableFile::Executable: {
		std::string error;
		auto job = ProcessJob::StartProgram({ToUtf8(path)}, ToUtf8(path.parent_path()), ProcessJob::Mode::Background,
											config::Current().outputLineLimit, &error);
		if (!job)
		{
			host_.ModalDialog().Open("実行できません", ToUtf8(path) + "\n" + error,
									 {Dialog::Button::Make("閉じる", {}, Dialog::ButtonKind::Cancel)}, host_.Viewport(),
									 host_.Font());
		}
		return;
	}
	case RunnableFile::Batch: {
		auto &bottom = host_.PanelAt(PanelId::Bottom);
		bottom.OpenCommandPromptTab();
		auto &tab = bottom.Current();
		tab.SetTitle(Tab::TitleFromPath(path));
		tab.PromptContent().RunBatchFile(path);
		host_.SetFocus(PanelId::Bottom);
		host_.SyncTextInput();
		return;
	}
	case RunnableFile::None: break;
	}
	host_.PanelAt(id).OpenFileInNewTab(path);
}
