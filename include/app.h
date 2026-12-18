#pragma once

#include "SDL3-wrapper/SDL3.h"
#include "SDL3-wrapper/SDL3_ttf.h"
#include <SDL3/SDL_init.h>
#include <array>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "action.h"
#include "app_actions.h"
#include "app_layout.h"
#include "app_menu.h"
#include "command_prompt.h"
#include "context_menu.h"
#include "dialog.h"
#include "file_drop_controller.h"
#include "file_operations.h"
#include "input_map.h"
#include "panel.h"
#include "session_controller.h"
#include "session_state.h"
#include "settings.h"
#include "tab.h"
#include "tab_drag_controller.h"
#include "text_renderer.h"
#include "theme.h"
#include "touch_input.h"
#include "transfer_controller.h"
#include "ui_types.h"

// AppMenuHost は非公開継承で実装する。AppMenu には境界インターフェースだけを見せる。
class App : private AppMenuHost, private AppActionsHost
{
	static constexpr int vsync = 1;

	std::unique_ptr<SDL3::Window> window;
	std::unique_ptr<SDL3::Renderer> renderer;
	std::unique_ptr<SDL3::TTF::Init> ttf;
	std::unique_ptr<SDL3::TTF::Font> font;
	TextRenderer textRenderer_;
	std::filesystem::path settingsPath_;
	SessionController session_;

	// タッチの指イベントを疑似マウスへ翻訳する。Init で生成する。
	std::unique_ptr<TouchInput> touch_;
	bool dispatchingTouchMouseEvent_ = false;
	bool touchGestureActive_ = false;
	SDL_WindowID touchWindowID_ = 0;
	Uint64 lastTouchEventTicks_ = 0;
	std::optional<SDL3::Point> lastTouchPoint_;

	std::array<Panel, PanelCount> panel{Panel{}, Panel{}, Panel{Tab::CreateCommandPromptTab()}};
	ContextMenu contextMenu_;
	Dialog dialog_;
	AppMenu menu_{*this};
	AppActions actions_{*this};
	PanelId focused = PanelId::Left;
	PanelId activeFiler = PanelId::Left;
	int bottom_panel_ypos = config::Current().bottomPanelY;
	std::optional<PanelId> maximized_;
	bool resizingBottom_ = false;
	bool dividerHovered_ = false;
	std::unique_ptr<SDL3::Cursor> resizeCursor_;
	bool textInputActive_ = false;
	bool quitConfirmed_ = false;

	Uint64 previousTicks_;
	// 開いているゲームパッド。ボタンイベントはここで開いたものだけが届く。
	std::vector<std::unique_ptr<SDL3::Gamepad>> gamepads_;
	struct GamepadTriggerState
	{
		SDL_JoystickID id;
		bool leftPressed = false;
		bool rightPressed = false;
	};
	std::vector<GamepadTriggerState> gamepadTriggerStates_;
	void OpenGamepad(SDL_JoystickID id);
	void CloseGamepad(SDL_JoystickID id);

	static constexpr Uint64 gamepadRepeatDelayMs = 400;
	static constexpr Uint64 gamepadRepeatIntervalMs = 80;
	struct GamepadButtonRepeat
	{
		SDL_JoystickID id;
		SDL_GamepadButton button;
		Action action;
		Uint64 nextRepeatTicks;
	};
	std::vector<GamepadButtonRepeat> gamepadButtonRepeats_;

	static constexpr Uint64 gamepadDoubleClickMs = 300;
	static constexpr int gamepadClickSlopPx = 10;
	struct GamepadClickState
	{
		bool hasLastClick = false;
		SDL_JoystickID gamepad = 0;
		Uint64 lastClickTicks = 0;
		SDL3::Point lastClickPoint{0, 0};
		Uint8 clicks = 1;
	};
	GamepadClickState gamepadLeftClick_;

	// ファイラー行のドラッグ＆ドロップ。押しただけでは開始せず、
	// 一定量動いた時点でドラッグ中とみなす。
	static constexpr int dragThreshold = 4;
	FileDropController fileDrop_;

	TabDragController tabDrag_;

	// タブバーのスクロール位置をいつ自動補正したかを覚えておく。
	// 「手動でずらしたスクロール」を毎フレーム元に戻さないため、描画時は
	// フォーカス・タブ数・幅が変わったときだけアクティブタブを表示する。
	struct TabScrollSync
	{
		bool valid = false;
		bool panelFocused = false;
		ui::Index focusedTab = 0;
		ui::Count tabCount = 0;
		int barWidth = 0;
		int stripWidth = 0;
	};
	std::array<TabScrollSync, PanelCount> tabScrollSync_;

	// コピー / 移動は 1 フレームに少しずつ進め、その間ダイアログで進捗を出す。
	TransferController transfer_;

	struct UnsavedTab
	{
		PanelId panel;
		ui::Index index;
		std::string label;
	};

	static std::string DescribeTabs(const std::vector<UnsavedTab> &tabs);

	std::vector<UnsavedTab> CollectUnsavedTabs(PanelId id, const std::vector<ui::Index> &indices) const;
	std::vector<UnsavedTab> AllUnsavedTabs() const;

	Tab MakeFallbackTab(PanelId id, const Tab &closed) const;
	void EnsurePanelNotEmpty(PanelId id, Tab fallback);
	void CloseTabs(PanelId id, std::vector<ui::Index> indices);
	void CloseTabWithFallback(PanelId id, ui::Index index);
	void ShowSaveError(const std::vector<UnsavedTab> &failed);
	void ConfirmUnsaved(const std::string &title, const std::vector<UnsavedTab> &tabs, const std::string &verb,
						const std::string &discardLabel, std::function<void()> onProceed);
	void ConfirmLossySave(const std::vector<UnsavedTab> &tabs, std::function<void()> onProceed);
	void SaveTabs(const std::vector<UnsavedTab> &tabs, std::function<void()> onProceed);
	void SaveEditor(TextEditor &editor) override;
	void RequestQuit() override;
	void CompleteQuit();
	void SaveSession(bool quitting, bool skipIfUnchanged = false);
	void RestoreSession();
	void ResolveSessionPath(const config::Settings &settings);

	void RequestCloseTab(PanelId id, ui::Index tabIndex) override { RequestCloseTabs(id, {tabIndex}); }
	void RequestCloseTabs(PanelId id, std::vector<ui::Index> indices) override;

	Panel &At(PanelId id) { return panel[ToIndex(id)]; }
	const Panel &At(PanelId id) const { return panel[ToIndex(id)]; }

	// AppMenuHost / AppActionsHost
	Panel &PanelAt(PanelId id) override { return At(id); }
	const Panel &PanelAt(PanelId id) const override { return At(id); }
	PanelId FocusedPanel() const override { return focused; }
	PanelId ActiveFilerPanel() const override { return activeFiler; }
	bool IsMaximized() const override { return maximized_.has_value(); }
	bool IsRunnableFile(const std::filesystem::path &path) const override;
	void OpenFileInPanel(PanelId id, const std::filesystem::path &path) override;
	void OpenEditorInPanel(PanelId id, const std::filesystem::path &path, TextEncoding encoding) override;
	SDL3::Rect Viewport() const override { return CurrentLayout().viewport; }
	SDL3::TTF::Font *Font() const override { return font.get(); }
	ContextMenu &Menu() override { return contextMenu_; }
	Dialog &ModalDialog() override { return dialog_; }
	AppMenu &Menus() override { return menu_; }

	void SyncTextInput() override;
	void SetFocus(PanelId next) override;
	void TogglePanelMaximized(PanelId id) override;
	void ToggleFullscreen() override;
	bool IsPanelMaximized(PanelId id) const override { return maximized_ && *maximized_ == id; }

	AppLayout CurrentLayout() const override
	{ return AppLayout::Compute(renderer.get(), font.get(), bottom_panel_ypos, maximized_); }

	void ResizeBottomTo(int y);
	void ApplyCursor();
	void UpdateDividerHover(const SDL3::Point &point);
	TouchInput::DragMode TouchDragMode(const SDL3::Point &point) const;
	// 2 本指のピンチ。画像プレビュー上なら中点を基準に拡大縮小する。
	void PinchZoom(float factor, const SDL3::Point &point);

	// SteamOS のゲームモード（gamescope セッション）かどうかの簡易判定。
	static bool IsSteamGameMode();

	void OpenSettings(PanelId promptPanel) override;
	void ReloadSettings(PanelId promptPanel) override;

	// 入力デバイスから Action を受け取り、アプリ共通の操作か
	// フォーカス中のタブ固有の操作へ振り分ける。
	bool PerformAction(Action action);

	void ApplyFileDropAction(const FileDropController::DropAction &action);
	void DrawTabDrag(SDL3::Renderer &r, const AppLayout &layout);

	void RefreshFilers();
	void BeginTransfer(std::vector<std::filesystem::path> paths, const std::filesystem::path &destination,
					   file_ops::Mode mode);
	void AdvanceTransfer();

	// マウスを離した位置で、ドラッグ元と種類に応じた操作を実行する。
	void FinishDrag(const SDL3::Point &point);

	void DrawDropTarget(SDL3::Renderer &r) const;

	// 全パネルの区切りと、フォーカス中のパネルの外枠を描く。
	void DrawPanelBorders(SDL3::Renderer &r, const AppLayout &layout) const;

	// レイアウト変更・タブの増減・フォーカス移動のときだけスクロールを補正する。
	void SyncTabScroll(PanelId id, Panel &p, const AppLayout &layout, const SDL3::Rect &area);
	void ScrollTabBar(PanelId id, int deltaPx);

	// タブバーの描画だけは App が所有するフォントと TextRenderer を使う。
	void DrawTabs(SDL3::Renderer &r, PanelId id, const SDL3::Rect &area, bool panelFocused, const AppLayout &layout);

	bool DispatchToFocused(const SDL_Event &event);

  public:
	~App() override {};

	SDL_AppResult Init(int argc, char *argv[]);
	SDL_AppResult HandleEvent(SDL_Event &event);
	SDL_AppResult Iterate();
};
