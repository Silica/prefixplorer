#pragma once

#include <string_view>

// 入力デバイスに依存しない操作の識別子。
// キーボード・タッチ・ゲームパッドは、それぞれの入力をこの Action に変換して
// App::PerformAction へ渡す。操作の実装側は入力デバイスを知らない。
enum class Action
{
	None,

	// アプリ / パネル / タブ
	CloseTab,
	NewTab,
	NextTab,
	PreviousTab,
	NextPanel,
	PreviousPanel,
	FocusPanelLeft,
	FocusPanelRight,
	FocusPanelBottom,
	FocusLeft,
	FocusRight,
	ToggleBottomPanel,
	TogglePanelMaximized,
	ToggleFullscreen,
	Quit,

	// ファイラー
	Activate,
	ActivateInNewTab,
	ActivateInOppositePanel,
	MoveUp,
	MoveDown,
	MovePageUp,
	MovePageDown,
	MoveHome,
	MoveEnd,
	GoParent,
	ToggleSelection,
	ClearSelection,
	Refresh,
	ShowContextMenu,
	NewFile,
	NewFolder,
	Rename,
	Delete,
	Filter,

	// テキストエディタ
	Save,
	Undo,
	Redo,
	Cut,
	Copy,
	Paste,
	SelectAll,
	Find,

	// コマンドプロンプト
	ClearOutput,
	ClearInput,
	CloseStandardInput,

	// 画像プレビュー
	ZoomIn,
	ZoomOut,
	ActualSize,
	FitToWindow,
	ScrollLeft,
	ScrollRight,
	ScrollUp,
	ScrollDown,
};

// Action を解釈できるコンテキスト。
// 同じキーでもタブの種類によって意味が変わるため、入力マップの解決時に
// フォーカス中のタブの種類を渡す。
enum class ActionContext
{
	Any,
	Filer,
	Editor,
	Prompt,
	Image,
	// モーダルな入力（エディタの検索バーなど）がキーを占有している状態。
	// Any の割り当てだけを許可し、内容固有の Action は実行しない。
	GlobalOnly,
	FilerFilter,
};

constexpr bool Matches(ActionContext binding, ActionContext current)
{
	if (binding == ActionContext::Any) return true;
	return current != ActionContext::GlobalOnly && binding == current;
}

constexpr std::string_view ActionName(Action action)
{
	switch (action)
	{
	case Action::None: return "none";
	case Action::CloseTab: return "tab.close";
	case Action::NewTab: return "tab.new";
	case Action::NextTab: return "tab.next";
	case Action::PreviousTab: return "tab.previous";
	case Action::NextPanel: return "panel.next";
	case Action::PreviousPanel: return "panel.previous";
	case Action::FocusPanelLeft: return "panel.focus-left";
	case Action::FocusPanelRight: return "panel.focus-right";
	case Action::FocusPanelBottom: return "panel.focus-bottom";
	case Action::FocusLeft: return "panel.focus-neighbor-left";
	case Action::FocusRight: return "panel.focus-neighbor-right";
	case Action::ToggleBottomPanel: return "panel.toggle-bottom";
	case Action::TogglePanelMaximized: return "panel.toggle-maximized";
	case Action::ToggleFullscreen: return "app.toggle-fullscreen";
	case Action::Quit: return "app.quit";
	case Action::Activate: return "filer.activate";
	case Action::ActivateInNewTab: return "filer.activate-new-tab";
	case Action::ActivateInOppositePanel: return "filer.activate-opposite-panel";
	case Action::MoveUp: return "filer.move-up";
	case Action::MoveDown: return "filer.move-down";
	case Action::MovePageUp: return "filer.move-page-up";
	case Action::MovePageDown: return "filer.move-page-down";
	case Action::MoveHome: return "filer.move-home";
	case Action::MoveEnd: return "filer.move-end";
	case Action::GoParent: return "filer.go-parent";
	case Action::ToggleSelection: return "filer.toggle-selection";
	case Action::ClearSelection: return "filer.clear-selection";
	case Action::Refresh: return "filer.refresh";
	case Action::ShowContextMenu: return "filer.show-context-menu";
	case Action::NewFile: return "filer.new-file";
	case Action::NewFolder: return "filer.new-folder";
	case Action::Rename: return "filer.rename";
	case Action::Delete: return "filer.delete";
	case Action::Filter: return "filer.filter";
	case Action::Save: return "editor.save";
	case Action::Undo: return "editor.undo";
	case Action::Redo: return "editor.redo";
	case Action::Cut: return "editor.cut";
	case Action::Copy: return "editor.copy";
	case Action::Paste: return "editor.paste";
	case Action::SelectAll: return "editor.select-all";
	case Action::Find: return "editor.find";
	case Action::ClearOutput: return "prompt.clear-output";
	case Action::ClearInput: return "prompt.clear-input";
	case Action::CloseStandardInput: return "prompt.close-stdin";
	case Action::ZoomIn: return "image.zoom-in";
	case Action::ZoomOut: return "image.zoom-out";
	case Action::ActualSize: return "image.actual-size";
	case Action::FitToWindow: return "image.fit-to-window";
	case Action::ScrollLeft: return "image.scroll-left";
	case Action::ScrollRight: return "image.scroll-right";
	case Action::ScrollUp: return "image.scroll-up";
	case Action::ScrollDown: return "image.scroll-down";
	}
	return "unknown";
}
