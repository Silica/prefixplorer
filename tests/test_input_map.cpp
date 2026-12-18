#include <doctest/doctest.h>

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_keycode.h>

#include "input_map.h"

namespace
{
SDL_KeyboardEvent Key(SDL_Keycode key, SDL_Keymod mod = SDL_KMOD_NONE)
{
	SDL_KeyboardEvent ev{};
	ev.type = SDL_EVENT_KEY_DOWN;
	ev.key = key;
	ev.mod = mod;
	return ev;
}

SDL_GamepadButtonEvent Button(SDL_GamepadButton button)
{
	SDL_GamepadButtonEvent ev{};
	ev.type = SDL_EVENT_GAMEPAD_BUTTON_DOWN;
	ev.button = static_cast<Uint8>(button);
	return ev;
}
} // namespace

TEST_CASE("InputMap: NormalizeModifiers folds left/right variants")
{
	CHECK(NormalizeModifiers(static_cast<SDL_Keymod>(SDL_KMOD_LCTRL | SDL_KMOD_RSHIFT | SDL_KMOD_NUM)) ==
		  static_cast<SDL_Keymod>(SDL_KMOD_CTRL | SDL_KMOD_SHIFT));
	CHECK(NormalizeModifiers(static_cast<SDL_Keymod>(SDL_KMOD_LALT | SDL_KMOD_RGUI)) ==
		  static_cast<SDL_Keymod>(SDL_KMOD_ALT | SDL_KMOD_GUI));
}

TEST_CASE("InputMap: MatchesModifiers respects ignore flag")
{
	CHECK(MatchesModifiers(SDL_KMOD_LSHIFT, SDL_KMOD_NONE, true));
	CHECK_FALSE(MatchesModifiers(SDL_KMOD_LSHIFT, SDL_KMOD_NONE, false));
	CHECK(MatchesModifiers(SDL_KMOD_RCTRL, SDL_KMOD_CTRL, false));
}

TEST_CASE("InputMap: global bindings resolve in any context")
{
	auto action = ResolveKeyAction(Key(SDLK_W, SDL_KMOD_LCTRL), ActionContext::Filer);
	REQUIRE(action.has_value());
	CHECK(*action == Action::CloseTab);

	action = ResolveKeyAction(Key(SDLK_W, SDL_KMOD_LCTRL), ActionContext::Editor);
	REQUIRE(action.has_value());
	CHECK(*action == Action::CloseTab);

	action = ResolveKeyAction(Key(SDLK_F6, SDL_KMOD_NONE), ActionContext::Image);
	REQUIRE(action.has_value());
	CHECK(*action == Action::NextPanel);

	action = ResolveKeyAction(Key(SDLK_F6, SDL_KMOD_LSHIFT), ActionContext::Prompt);
	REQUIRE(action.has_value());
	CHECK(*action == Action::PreviousPanel);
}

TEST_CASE("InputMap: context-specific bindings do not leak across contexts")
{
	CHECK_FALSE(ResolveKeyAction(Key(SDLK_S, SDL_KMOD_CTRL), ActionContext::Filer).has_value());
	auto save = ResolveKeyAction(Key(SDLK_S, SDL_KMOD_LCTRL), ActionContext::Editor);
	REQUIRE(save.has_value());
	CHECK(*save == Action::Save);

	CHECK_FALSE(ResolveKeyAction(Key(SDLK_RETURN, SDL_KMOD_NONE), ActionContext::Editor).has_value());
	auto activate = ResolveKeyAction(Key(SDLK_RETURN, SDL_KMOD_NONE), ActionContext::Filer);
	REQUIRE(activate.has_value());
	CHECK(*activate == Action::Activate);
}

TEST_CASE("InputMap: GlobalOnly allows only Any-context bindings")
{
	auto close = ResolveKeyAction(Key(SDLK_W, SDL_KMOD_CTRL), ActionContext::GlobalOnly);
	REQUIRE(close.has_value());
	CHECK(*close == Action::CloseTab);

	// Editor-specific binding must be blocked while modal input owns keys.
	CHECK_FALSE(ResolveKeyAction(Key(SDLK_S, SDL_KMOD_CTRL), ActionContext::GlobalOnly).has_value());
	CHECK_FALSE(ResolveKeyAction(Key(SDLK_F, SDL_KMOD_CTRL), ActionContext::GlobalOnly).has_value());
}

TEST_CASE("InputMap: FilerFilter allows global and filter bindings but not normal filer bindings")
{
	auto filter = ResolveKeyAction(Key(SDLK_F, SDL_KMOD_CTRL), ActionContext::FilerFilter);
	REQUIRE(filter.has_value());
	CHECK(*filter == Action::Filter);

	auto nextTab = ResolveKeyAction(Key(SDLK_TAB, SDL_KMOD_CTRL), ActionContext::FilerFilter);
	REQUIRE(nextTab.has_value());
	CHECK(*nextTab == Action::NextTab);

	// Plain filer actions should not fire while filter input is active.
	CHECK_FALSE(ResolveKeyAction(Key(SDLK_RETURN, SDL_KMOD_NONE), ActionContext::FilerFilter).has_value());
	CHECK_FALSE(ResolveKeyAction(Key(SDLK_SPACE, SDL_KMOD_NONE), ActionContext::FilerFilter).has_value());
	CHECK_FALSE(ResolveKeyAction(Key(SDLK_DELETE, SDL_KMOD_NONE), ActionContext::FilerFilter).has_value());
}

TEST_CASE("InputMap: filer bindings distinguish modifier combinations")
{
	auto activate = ResolveKeyAction(Key(SDLK_RETURN, SDL_KMOD_NONE), ActionContext::Filer);
	REQUIRE(activate.has_value());
	CHECK(*activate == Action::Activate);

	auto newTab = ResolveKeyAction(Key(SDLK_RETURN, SDL_KMOD_LCTRL), ActionContext::Filer);
	REQUIRE(newTab.has_value());
	CHECK(*newTab == Action::ActivateInNewTab);

	auto opposite = ResolveKeyAction(Key(SDLK_RETURN, SDL_KMOD_LSHIFT), ActionContext::Filer);
	REQUIRE(opposite.has_value());
	CHECK(*opposite == Action::ActivateInOppositePanel);

	auto oppositeBoth = ResolveKeyAction(Key(SDLK_RETURN, static_cast<SDL_Keymod>(SDL_KMOD_LCTRL | SDL_KMOD_LSHIFT)),
										 ActionContext::Filer);
	REQUIRE(oppositeBoth.has_value());
	CHECK(*oppositeBoth == Action::ActivateInOppositePanel);
}

TEST_CASE("InputMap: ignoreModifiers bindings match with extra modifiers")
{
	auto up = ResolveKeyAction(Key(SDLK_UP, SDL_KMOD_LSHIFT), ActionContext::Filer);
	REQUIRE(up.has_value());
	CHECK(*up == Action::MoveUp);

	auto pageDown = ResolveKeyAction(Key(SDLK_PAGEDOWN, SDL_KMOD_LALT), ActionContext::Filer);
	REQUIRE(pageDown.has_value());
	CHECK(*pageDown == Action::MovePageDown);
}

TEST_CASE("InputMap: image bindings ignore modifiers for symbol-like keys")
{
	auto zoom = ResolveKeyAction(Key(SDLK_EQUALS, SDL_KMOD_LSHIFT), ActionContext::Image);
	REQUIRE(zoom.has_value());
	CHECK(*zoom == Action::ZoomIn);

	auto zoomMinus = ResolveKeyAction(Key(SDLK_MINUS, SDL_KMOD_RCTRL), ActionContext::Image);
	REQUIRE(zoomMinus.has_value());
	CHECK(*zoomMinus == Action::ZoomOut);

	// FitToWindow is mapped to F (ignore modifiers) in image context.
	auto fit = ResolveKeyAction(Key(SDLK_F, SDL_KMOD_NONE), ActionContext::Image);
	REQUIRE(fit.has_value());
	CHECK(*fit == Action::FitToWindow);
}

TEST_CASE("InputMap: editor find and prompt bindings resolve")
{
	auto find = ResolveKeyAction(Key(SDLK_F, SDL_KMOD_CTRL), ActionContext::Editor);
	REQUIRE(find.has_value());
	CHECK(*find == Action::Find);

	auto clear = ResolveKeyAction(Key(SDLK_L, SDL_KMOD_CTRL), ActionContext::Prompt);
	REQUIRE(clear.has_value());
	CHECK(*clear == Action::ClearOutput);

	auto eof = ResolveKeyAction(Key(SDLK_D, SDL_KMOD_CTRL), ActionContext::Prompt);
	REQUIRE(eof.has_value());
	CHECK(*eof == Action::CloseStandardInput);
}

TEST_CASE("InputMap: gamepad bindings are context-aware")
{
	auto up = ResolveGamepadAction(Button(SDL_GAMEPAD_BUTTON_DPAD_UP), ActionContext::Filer);
	REQUIRE(up.has_value());
	CHECK(*up == Action::MoveUp);

	// Same button is not mapped in editor context.
	CHECK_FALSE(ResolveGamepadAction(Button(SDL_GAMEPAD_BUTTON_DPAD_UP), ActionContext::Editor).has_value());

	auto close = ResolveGamepadAction(Button(SDL_GAMEPAD_BUTTON_BACK), ActionContext::Editor);
	REQUIRE(close.has_value());
	CHECK(*close == Action::CloseTab);
}
