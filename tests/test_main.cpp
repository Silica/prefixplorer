#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest/doctest.h>

#include <SDL3/SDL.h>

int main(int argc, char **argv)
{
	doctest::Context context;
	context.applyCommandLine(argc, argv);

	// テストは画面なしで動かす。SDL の描画結果はソフトウェアレンダラーで検証する。
	SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
	if (!SDL_Init(SDL_INIT_VIDEO))
	{
		SDL_Log("SDL_Init failed: %s", SDL_GetError());
		return 1;
	}

	const int result = context.run();
	SDL_Quit();
	return result;
}
