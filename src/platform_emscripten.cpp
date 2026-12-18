
#include <SDL3/SDL_process.h>

SDL_Process *SDL_CreateProcess(const char *const *args, bool pipe_stdio)
{
	SDL_SetError("SDL_CreateProcess is not supported on Emscripten");
	return NULL;
}

SDL_Process *SDL_CreateProcessWithProperties(SDL_PropertiesID props)
{
	SDL_SetError("SDL_CreateProcessWithProperties is not supported on Emscripten");
	return NULL;
}

void SDL_DestroyProcess(SDL_Process *process) { SDL_SetError("SDL_DestroyProcess is not supported on Emscripten"); }

SDL_IOStream *SDL_GetProcessInput(SDL_Process *process)
{
	SDL_SetError("SDL_GetProcessInput is not supported on Emscripten");
	return NULL;
}

SDL_IOStream *SDL_GetProcessOutput(SDL_Process *process)
{
	SDL_SetError("SDL_GetProcessOutput is not supported on Emscripten");
	return NULL;
}

SDL_PropertiesID SDL_GetProcessProperties(SDL_Process *process)
{
	SDL_SetError("SDL_GetProcessProperties is not supported on Emscripten");
	return 0;
}

bool SDL_KillProcess(SDL_Process *process, bool force)
{
	SDL_SetError("SDL_KillProcess is not supported on Emscripten");
	return false;
}

void *SDL_ReadProcess(SDL_Process *process, size_t *datasize, int *exitcode)
{
	SDL_SetError("SDL_ReadProcess is not supported on Emscripten");
	return NULL;
}

bool SDL_WaitProcess(SDL_Process *process, bool block, int *exitcode)
{
	SDL_SetError("SDL_WaitProcess is not supported on Emscripten");
	return false;
}
