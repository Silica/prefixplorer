#include <SDL3/SDL_init.h>
#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "app.h"

using namespace SDL3;

SDL_AppResult SDL_AppInit(void **appstate, int argc, char *argv[])
{
	SDL_SetHint(SDL_HINT_APP_ID, "io.github.silica.app.prefixplorer");
	SDL_SetHint(SDL_HINT_APP_NAME, "Prefix Explorer");
	// タッチは自前で疑似マウスへ翻訳する。SDL の合成と併用すると
	// タップや長押しが二重に届くため、ここで切っておく。
	SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
	SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "0");

	if (!SDL::Init(SDL_INIT_VIDEO))
	{
		SDL::LogError();
		return SDL_APP_FAILURE;
	}
	// ゲームパッドが使えない環境でも、キーボードとマウスで起動できるようにする。
	if (!SDL::InitSubSystem(SDL_INIT_GAMEPAD)) SDL::LogError();

	auto app = new App;
	*appstate = app;
	return app->Init(argc, argv);
}

SDL_AppResult SDL_AppEvent(void *appstate, SDL_Event *event) { return ((App *)appstate)->HandleEvent(*event); }

SDL_AppResult SDL_AppIterate(void *appstate)
{
	auto &app = *(App *)appstate;
	return app.Iterate();
}

void SDL_AppQuit(void *appstate, SDL_AppResult) { delete (App *)appstate; }
