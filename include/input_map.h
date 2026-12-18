#pragma once

#include <SDL3/SDL_keycode.h>
#include <optional>

#include "SDL3-wrapper/SDL3.h"

#include "action.h"

// キーボードの割り当て表。入力デバイスごとの違いはこの層だけに閉じ込め、
// 実行側は Action だけを見る。将来ゲームパッドやタッチも同じ Action を返す
// Resolve* 関数を追加すれば、操作の実装を共有できる。
struct KeyBinding
{
	SDL_Keycode key;
	SDL_Keymod mod;
	Action action;
	ActionContext context;
	// 文字キーなど、Shift の有無で keycode が変わる入力を扱うための逃げ道。
	// true の場合は修飾キーを比較しない。
	bool ignoreModifiers = false;
};

// SDL の mod は左右どちらかのキーだけが立つことがあるため、
// 比較用に「Ctrl / Shift / Alt / GUI が押されているか」へ正規化する。
constexpr SDL_Keymod NormalizeModifiers(SDL_Keymod mod)
{
	SDL_Keymod result = SDL_KMOD_NONE;
	if ((mod & SDL_KMOD_CTRL) != 0) result = static_cast<SDL_Keymod>(result | SDL_KMOD_CTRL);
	if ((mod & SDL_KMOD_SHIFT) != 0) result = static_cast<SDL_Keymod>(result | SDL_KMOD_SHIFT);
	if ((mod & SDL_KMOD_ALT) != 0) result = static_cast<SDL_Keymod>(result | SDL_KMOD_ALT);
	if ((mod & SDL_KMOD_GUI) != 0) result = static_cast<SDL_Keymod>(result | SDL_KMOD_GUI);
	return result;
}

constexpr bool MatchesModifiers(SDL_Keymod actual, SDL_Keymod expected, bool ignore)
{
	if (ignore) return true;
	return NormalizeModifiers(actual) == NormalizeModifiers(expected);
}

inline constexpr KeyBinding keyBindings[] = {
	// アプリ / タブ / パネル。内容に関係なく使える。
	{SDLK_W, SDL_KMOD_CTRL, Action::CloseTab, ActionContext::Any},
	{SDLK_F4, SDL_KMOD_CTRL, Action::CloseTab, ActionContext::Any},
	{SDLK_T, SDL_KMOD_CTRL, Action::NewTab, ActionContext::Any},
	{SDLK_TAB, SDL_KMOD_CTRL, Action::NextTab, ActionContext::Any},
	{SDLK_TAB, static_cast<SDL_Keymod>(SDL_KMOD_CTRL | SDL_KMOD_SHIFT), Action::PreviousTab, ActionContext::Any},
	{SDLK_PAGEDOWN, SDL_KMOD_CTRL, Action::NextTab, ActionContext::Any},
	{SDLK_PAGEUP, SDL_KMOD_CTRL, Action::PreviousTab, ActionContext::Any},
	{SDLK_J, SDL_KMOD_CTRL, Action::ToggleBottomPanel, ActionContext::Any},
	{SDLK_F6, SDL_KMOD_NONE, Action::NextPanel, ActionContext::Any},
	{SDLK_F6, SDL_KMOD_SHIFT, Action::PreviousPanel, ActionContext::Any},
	{SDLK_1, SDL_KMOD_CTRL, Action::FocusPanelLeft, ActionContext::Any},
	{SDLK_2, SDL_KMOD_CTRL, Action::FocusPanelRight, ActionContext::Any},
	{SDLK_3, SDL_KMOD_CTRL, Action::FocusPanelBottom, ActionContext::Any},
	{SDLK_F11, SDL_KMOD_NONE, Action::TogglePanelMaximized, ActionContext::Any},
	{SDLK_F11, static_cast<SDL_Keymod>(SDL_KMOD_CTRL | SDL_KMOD_SHIFT), Action::ToggleFullscreen, ActionContext::Any},

	// ファイラー。上下のカーソル移動は修飾キーの有無を問わない。
	// 左右はカーソル移動ではなく、隣のパネルへのフォーカス移動に使う。
	{SDLK_UP, SDL_KMOD_NONE, Action::MoveUp, ActionContext::Filer, true},
	{SDLK_DOWN, SDL_KMOD_NONE, Action::MoveDown, ActionContext::Filer, true},
	{SDLK_PAGEUP, SDL_KMOD_NONE, Action::MovePageUp, ActionContext::Filer, true},
	{SDLK_PAGEDOWN, SDL_KMOD_NONE, Action::MovePageDown, ActionContext::Filer, true},
	{SDLK_LEFT, SDL_KMOD_NONE, Action::FocusLeft, ActionContext::Filer},
	{SDLK_RIGHT, SDL_KMOD_NONE, Action::FocusRight, ActionContext::Filer},
	{SDLK_HOME, SDL_KMOD_NONE, Action::MoveHome, ActionContext::Filer, true},
	{SDLK_END, SDL_KMOD_NONE, Action::MoveEnd, ActionContext::Filer, true},
	{SDLK_RETURN, SDL_KMOD_NONE, Action::Activate, ActionContext::Filer},
	{SDLK_KP_ENTER, SDL_KMOD_NONE, Action::Activate, ActionContext::Filer},
	{SDLK_RETURN, SDL_KMOD_CTRL, Action::ActivateInNewTab, ActionContext::Filer},
	{SDLK_KP_ENTER, SDL_KMOD_CTRL, Action::ActivateInNewTab, ActionContext::Filer},
	{SDLK_RETURN, SDL_KMOD_SHIFT, Action::ActivateInOppositePanel, ActionContext::Filer},
	{SDLK_KP_ENTER, SDL_KMOD_SHIFT, Action::ActivateInOppositePanel, ActionContext::Filer},
	{SDLK_RETURN, static_cast<SDL_Keymod>(SDL_KMOD_CTRL | SDL_KMOD_SHIFT), Action::ActivateInOppositePanel,
	 ActionContext::Filer},
	{SDLK_KP_ENTER, static_cast<SDL_Keymod>(SDL_KMOD_CTRL | SDL_KMOD_SHIFT), Action::ActivateInOppositePanel,
	 ActionContext::Filer},
	{SDLK_BACKSPACE, SDL_KMOD_NONE, Action::GoParent, ActionContext::Filer, true},
	{SDLK_SPACE, SDL_KMOD_NONE, Action::ToggleSelection, ActionContext::Filer, true},
	{SDLK_A, SDL_KMOD_CTRL, Action::SelectAll, ActionContext::Filer},
	{SDLK_ESCAPE, SDL_KMOD_NONE, Action::ClearSelection, ActionContext::Filer},
	{SDLK_F5, SDL_KMOD_NONE, Action::Refresh, ActionContext::Filer, true},
	{SDLK_F, SDL_KMOD_CTRL, Action::Filter, ActionContext::Filer},
	{SDLK_F, SDL_KMOD_CTRL, Action::Filter, ActionContext::FilerFilter},
	{SDLK_F3, SDL_KMOD_NONE, Action::Filter, ActionContext::Filer},
	// コンテキストメニュー（キーボード/コントローラー想定）。押下位置に依らず行を基準に開く。
	{SDLK_APPLICATION, SDL_KMOD_NONE, Action::ShowContextMenu, ActionContext::Filer, true},
	{SDLK_F10, SDL_KMOD_SHIFT, Action::ShowContextMenu, ActionContext::Filer, true},
	{SDLK_F2, SDL_KMOD_NONE, Action::Rename, ActionContext::Filer, true},
	{SDLK_DELETE, SDL_KMOD_NONE, Action::Delete, ActionContext::Filer, true},

	// テキストエディタ
	{SDLK_S, SDL_KMOD_CTRL, Action::Save, ActionContext::Editor},
	{SDLK_Z, SDL_KMOD_CTRL, Action::Undo, ActionContext::Editor},
	{SDLK_Y, SDL_KMOD_CTRL, Action::Redo, ActionContext::Editor},
	{SDLK_Z, static_cast<SDL_Keymod>(SDL_KMOD_CTRL | SDL_KMOD_SHIFT), Action::Redo, ActionContext::Editor},
	{SDLK_X, SDL_KMOD_CTRL, Action::Cut, ActionContext::Editor},
	{SDLK_C, SDL_KMOD_CTRL, Action::Copy, ActionContext::Editor},
	{SDLK_V, SDL_KMOD_CTRL, Action::Paste, ActionContext::Editor},
	{SDLK_A, SDL_KMOD_CTRL, Action::SelectAll, ActionContext::Editor},
	{SDLK_F, SDL_KMOD_CTRL, Action::Find, ActionContext::Editor},
	{SDLK_F3, SDL_KMOD_NONE, Action::Find, ActionContext::Editor},

	// コマンドプロンプト
	{SDLK_L, SDL_KMOD_CTRL, Action::ClearOutput, ActionContext::Prompt},
	{SDLK_U, SDL_KMOD_CTRL, Action::ClearInput, ActionContext::Prompt},
	{SDLK_D, SDL_KMOD_CTRL, Action::CloseStandardInput, ActionContext::Prompt},
	{SDLK_Z, SDL_KMOD_CTRL, Action::CloseStandardInput, ActionContext::Prompt},

	// 画像プレビュー。記号キーは Shift で keycode が変わるため修飾キーを無視する。
	{SDLK_PLUS, SDL_KMOD_NONE, Action::ZoomIn, ActionContext::Image, true},
	{SDLK_EQUALS, SDL_KMOD_NONE, Action::ZoomIn, ActionContext::Image, true},
	{SDLK_KP_PLUS, SDL_KMOD_NONE, Action::ZoomIn, ActionContext::Image, true},
	{SDLK_SEMICOLON, SDL_KMOD_NONE, Action::ZoomIn, ActionContext::Image, true},
	{SDLK_MINUS, SDL_KMOD_NONE, Action::ZoomOut, ActionContext::Image, true},
	{SDLK_KP_MINUS, SDL_KMOD_NONE, Action::ZoomOut, ActionContext::Image, true},
	{SDLK_0, SDL_KMOD_NONE, Action::ActualSize, ActionContext::Image, true},
	{SDLK_KP_0, SDL_KMOD_NONE, Action::ActualSize, ActionContext::Image, true},
	{SDLK_F, SDL_KMOD_NONE, Action::FitToWindow, ActionContext::Image, true},
	{SDLK_LEFT, SDL_KMOD_NONE, Action::ScrollLeft, ActionContext::Image, true},
	{SDLK_RIGHT, SDL_KMOD_NONE, Action::ScrollRight, ActionContext::Image, true},
	{SDLK_UP, SDL_KMOD_NONE, Action::ScrollUp, ActionContext::Image, true},
	{SDLK_DOWN, SDL_KMOD_NONE, Action::ScrollDown, ActionContext::Image, true},
};

inline std::optional<Action> ResolveKeyAction(const SDL_KeyboardEvent &key, ActionContext context)
{
	for (const auto &binding : keyBindings)
	{
		if (binding.key != key.key || !Matches(binding.context, context)) continue;
		if (!MatchesModifiers(key.mod, binding.mod, binding.ignoreModifiers)) continue;
		return binding.action;
	}
	return std::nullopt;
}

// ゲームパッドの割り当て表。キーボードと同じ Action を返し、操作の実装を共有する。
struct GamepadBinding
{
	SDL_GamepadButton button;
	Action action;
	ActionContext context;
};

inline constexpr GamepadBinding gamepadBindings[] = {
	// タブ
	{SDL_GAMEPAD_BUTTON_BACK, Action::CloseTab, ActionContext::Any},
	// ファイラー
	{SDL_GAMEPAD_BUTTON_DPAD_UP, Action::MoveUp, ActionContext::Filer},
	{SDL_GAMEPAD_BUTTON_DPAD_DOWN, Action::MoveDown, ActionContext::Filer},
	{SDL_GAMEPAD_BUTTON_DPAD_LEFT, Action::FocusLeft, ActionContext::Filer},
	{SDL_GAMEPAD_BUTTON_DPAD_RIGHT, Action::FocusRight, ActionContext::Filer},
	{SDL_GAMEPAD_BUTTON_SOUTH, Action::Activate, ActionContext::Filer},
	{SDL_GAMEPAD_BUTTON_EAST, Action::GoParent, ActionContext::Filer},
	{SDL_GAMEPAD_BUTTON_NORTH, Action::ShowContextMenu, ActionContext::Filer},

	// 他は未割り当て。
};

inline std::optional<Action> ResolveGamepadAction(const SDL_GamepadButtonEvent &button, ActionContext context)
{
	for (const auto &binding : gamepadBindings)
	{
		if (binding.button != button.button || !Matches(binding.context, context)) continue;
		return binding.action;
	}
	return std::nullopt;
}
