#include <doctest/doctest.h>

#include <SDL3/SDL.h>
#include <string>

#include "dialog.h"

namespace
{
SDL_Event TextInputEvent(const char *text)
{
	SDL_Event event{};
	event.type = SDL_EVENT_TEXT_INPUT;
	event.text.text = text;
	return event;
}

SDL_Event KeyDown(SDL_Keycode key, SDL_Keymod mod = SDL_KMOD_NONE)
{
	SDL_Event event{};
	event.type = SDL_EVENT_KEY_DOWN;
	event.key.key = key;
	event.key.mod = mod;
	return event;
}
} // namespace

TEST_CASE("Dialog input returns entered text through button action")
{
	Dialog dialog;
	SDL3::Rect viewport{0, 0, 800, 600};

	std::string submitted;
	dialog.OpenInput("Rename", "Enter a new name:", "old.txt",
	                 {Dialog::Button::Make("OK",
	                                       [&] { submitted = dialog.InputText(); },
	                                       Dialog::ButtonKind::Default),
	                  Dialog::Button::Make("Cancel", {}, Dialog::ButtonKind::Cancel)},
	                 viewport, nullptr);

	CHECK(dialog.IsOpen());
	CHECK(dialog.WantsTextInput());
	CHECK(dialog.InputText() == "old.txt");

	// Move to end and append.
	CHECK(dialog.HandleEvent(KeyDown(SDLK_END)));
	CHECK(dialog.HandleEvent(TextInputEvent("_new")));

	CHECK(dialog.HandleEvent(KeyDown(SDLK_RETURN)));

	CHECK_FALSE(dialog.IsOpen());
	CHECK(submitted == "old.txt_new");
}

TEST_CASE("Dialog input supports backspace and cancel")
{
	Dialog dialog;
	SDL3::Rect viewport{0, 0, 800, 600};

	bool canceled = false;
	dialog.OpenInput("New file", "Name:", "note.txt",
	                 {Dialog::Button::Make("Create", [] {}, Dialog::ButtonKind::Default),
	                  Dialog::Button::Make("Cancel", [&] { canceled = true; }, Dialog::ButtonKind::Cancel)},
	                 viewport, nullptr);

	CHECK(dialog.HandleEvent(KeyDown(SDLK_BACKSPACE))); // removes 't'
	CHECK(dialog.HandleEvent(KeyDown(SDLK_BACKSPACE))); // removes 'x'
	CHECK(dialog.HandleEvent(KeyDown(SDLK_BACKSPACE))); // removes 't'
	CHECK(dialog.HandleEvent(KeyDown(SDLK_BACKSPACE))); // removes '.'
	CHECK(dialog.HandleEvent(TextInputEvent(".md")));

	CHECK(dialog.InputText() == "note.md");

	CHECK(dialog.HandleEvent(KeyDown(SDLK_ESCAPE)));
	CHECK_FALSE(dialog.IsOpen());
	CHECK(canceled);
}

TEST_CASE("Dialog input supports cursor move/home/end/delete")
{
	Dialog dialog;
	SDL3::Rect viewport{0, 0, 800, 600};
	dialog.OpenInput("Name", "", "abc",
	                 {Dialog::Button::Make("OK", [] {}, Dialog::ButtonKind::Default),
	                  Dialog::Button::Make("Cancel", {}, Dialog::ButtonKind::Cancel)},
	                 viewport, nullptr);

	CHECK(dialog.HandleEvent(KeyDown(SDLK_HOME)));
	CHECK(dialog.HandleEvent(TextInputEvent("X")));
	CHECK(dialog.InputText() == "Xabc");

	CHECK(dialog.HandleEvent(KeyDown(SDLK_END)));
	CHECK(dialog.HandleEvent(TextInputEvent("Y")));
	CHECK(dialog.InputText() == "XabcY");

	CHECK(dialog.HandleEvent(KeyDown(SDLK_HOME)));
	CHECK(dialog.HandleEvent(KeyDown(SDLK_DELETE))); // deletes X
	CHECK(dialog.InputText() == "abcY");

	CHECK(dialog.HandleEvent(KeyDown(SDLK_RIGHT)));
	CHECK(dialog.HandleEvent(KeyDown(SDLK_RIGHT)));
	CHECK(dialog.HandleEvent(KeyDown(SDLK_BACKSPACE))); // deletes 'b'
	CHECK(dialog.InputText() == "acY");
}
