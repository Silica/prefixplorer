#include <doctest/doctest.h>

#include <vector>

#include "SDL3-wrapper/SDL3.h"
#include "touch_input.h"

namespace
{
struct TestRenderer
{
	SDL3::Window window;
	SDL3::Renderer renderer;

	TestRenderer() : window("touch test", 100, 100, SDL_WINDOW_HIDDEN), renderer(window) {}

	explicit operator bool() const { return window && renderer; }
};

SDL_Event FingerEvent(SDL_EventType type, SDL_WindowID windowID, SDL_FingerID fingerID)
{
	SDL_Event event{};
	event.type = type;
	event.tfinger.windowID = windowID;
	event.tfinger.touchID = 1;
	event.tfinger.fingerID = fingerID;
	event.tfinger.x = 0.25f;
	event.tfinger.y = 0.5f;
	return event;
}
} // namespace

TEST_CASE("TouchInput: releasing after a long press does not emit a tap")
{
	TestRenderer target;
	REQUIRE(target);

	std::vector<SDL_Event> emitted;
	TouchInput touch([&](const SDL_Event &event) { emitted.push_back(event); },
					 [](const SDL3::Point &) { return TouchInput::DragMode::None; });

	auto down = FingerEvent(SDL_EVENT_FINGER_DOWN, target.window.GetID(), 1);
	REQUIRE(touch.HandleEvent(down, target.renderer));
	SDL_Delay(510);
	touch.Update();

	REQUIRE(emitted.size() == 2);
	CHECK(emitted[0].type == SDL_EVENT_MOUSE_BUTTON_DOWN);
	CHECK(emitted[0].button.button == SDL_BUTTON_RIGHT);
	CHECK(emitted[1].type == SDL_EVENT_MOUSE_BUTTON_UP);
	CHECK(emitted[1].button.button == SDL_BUTTON_RIGHT);

	auto up = FingerEvent(SDL_EVENT_FINGER_UP, target.window.GetID(), 1);
	REQUIRE(touch.HandleEvent(up, target.renderer));
	CHECK(emitted.size() == 2);
}

TEST_CASE("TouchInput: a long press breaks the previous double-tap sequence")
{
	TestRenderer target;
	REQUIRE(target);

	std::vector<SDL_Event> emitted;
	TouchInput touch([&](const SDL_Event &event) { emitted.push_back(event); },
					 [](const SDL3::Point &) { return TouchInput::DragMode::None; });

	auto down = FingerEvent(SDL_EVENT_FINGER_DOWN, target.window.GetID(), 1);
	REQUIRE(touch.HandleEvent(down, target.renderer));
	auto up = FingerEvent(SDL_EVENT_FINGER_UP, target.window.GetID(), 1);
	REQUIRE(touch.HandleEvent(up, target.renderer));
	REQUIRE(emitted.size() == 2);
	CHECK(emitted[0].button.clicks == 1);

	REQUIRE(touch.HandleEvent(down, target.renderer));
	SDL_Delay(510);
	touch.Update();
	REQUIRE(touch.HandleEvent(up, target.renderer));
	REQUIRE(emitted.size() == 4);

	REQUIRE(touch.HandleEvent(down, target.renderer));
	REQUIRE(touch.HandleEvent(up, target.renderer));
	REQUIRE(emitted.size() == 6);
	CHECK(emitted[4].type == SDL_EVENT_MOUSE_BUTTON_DOWN);
	CHECK(emitted[4].button.clicks == 1);
}

TEST_CASE("TouchInput: canceling a drag releases the synthetic mouse button")
{
	TestRenderer target;
	REQUIRE(target);

	std::vector<SDL_Event> emitted;
	TouchInput touch([&](const SDL_Event &event) { emitted.push_back(event); },
					 [](const SDL3::Point &) { return TouchInput::DragMode::Mouse; });

	auto down = FingerEvent(SDL_EVENT_FINGER_DOWN, target.window.GetID(), 1);
	REQUIRE(touch.HandleEvent(down, target.renderer));
	auto motion = FingerEvent(SDL_EVENT_FINGER_MOTION, target.window.GetID(), 1);
	motion.tfinger.x = 0.5f;
	REQUIRE(touch.HandleEvent(motion, target.renderer));

	REQUIRE(emitted.size() == 2);
	CHECK(emitted[0].type == SDL_EVENT_MOUSE_BUTTON_DOWN);
	CHECK(emitted[0].button.button == SDL_BUTTON_LEFT);

	touch.Cancel();
	REQUIRE(emitted.size() == 4);
	CHECK(emitted[2].type == SDL_EVENT_MOUSE_MOTION);
	CHECK(emitted[3].type == SDL_EVENT_MOUSE_BUTTON_UP);
	CHECK(emitted[3].button.button == SDL_BUTTON_LEFT);
}
