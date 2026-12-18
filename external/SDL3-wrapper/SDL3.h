// SPDX-License-Identifier: Zlib
/*
 * Copyright (c) 2026 Silica (https://github.com/Silica/SDL3-wrapper)
 *
 * This software is provided 'as-is', without any express or implied
 * warranty. In no event will the authors be held liable for any damages
 * arising from the use of this software.
 *
 * Permission is granted to anyone to use this software for any purpose,
 * including commercial applications, and to alter it and redistribute it
 * freely, subject to the following restrictions:
 *
 * 1. The origin of this software must not be misrepresented; you must not
 *    claim that you wrote the original software. If you use this software
 *    in a product, an acknowledgment in the product documentation would be
 *    appreciated but is not required.
 * 2. Altered source versions must be plainly marked as such, and must not
 *    misrepresented as being the original software.
 * 3. This notice may not be removed or altered from any source distribution.
 */

#pragma once

#include <SDL3/SDL.h>

#include <compare>
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace SDL3
{
using size_t = std::size_t;
class noncopyable
{
	noncopyable(const noncopyable &) = delete;
	noncopyable(noncopyable &&) = delete;
	noncopyable &operator=(const noncopyable &) = delete;
	noncopyable &operator=(noncopyable &&) = delete;

  protected:
	noncopyable() = default;
};

struct Color
{
	SDL_Color color;
	constexpr Color() : color{0xFF, 0xFF, 0xFF, 0xFF} {}
	constexpr Color(Uint32 argb)
	{
		color.r = static_cast<Uint8>((argb >> 16) & 0xFF);
		color.g = static_cast<Uint8>((argb >> 8) & 0xFF);
		color.b = static_cast<Uint8>(argb & 0xFF);
		color.a = static_cast<Uint8>((argb >> 24) & 0xFF);
	}
	constexpr Color(Uint8 r, Uint8 g, Uint8 b, Uint8 a = SDL_ALPHA_OPAQUE)
	{
		color.r = r;
		color.g = g;
		color.b = b;
		color.a = a;
	}
	constexpr operator SDL_Color *() { return &color; }
	constexpr operator const SDL_Color *() const { return &color; }
	constexpr Uint32 toUint32() const
	{
		return (Uint32(color.a) << 24) | (Uint32(color.r) << 16) | (Uint32(color.g) << 8) | Uint32(color.b);
	}
	constexpr operator Uint32() { return toUint32(); }
	constexpr operator Uint32() const { return toUint32(); }
	static const Color White;
	static const Color Black;
	static const Color Red;
	static const Color Green;
	static const Color Blue;
	static const Color Yellow;
	static const Color Magenta;
	static const Color Cyan;
	static const Color Gray;
	static const Color Maroon;
	static const Color DarkGreen;
	static const Color Navy;
	static const Color Olive;
	static const Color Purple;
	static const Color Teal;
	static const Color Transparent;
};
inline constexpr Color Colors{0, 0, 0};
inline constexpr Color Color::White{255, 255, 255};
inline constexpr Color Color::Black{0, 0, 0};
inline constexpr Color Color::Red{255, 0, 0};
inline constexpr Color Color::Green{0, 255, 0};
inline constexpr Color Color::Blue{0, 0, 255};
inline constexpr Color Color::Yellow{255, 255, 0};
inline constexpr Color Color::Magenta{255, 0, 255};
inline constexpr Color Color::Cyan{0, 255, 255};
inline constexpr Color Color::Gray{128, 128, 128};
inline constexpr Color Color::Maroon{128, 0, 0};
inline constexpr Color Color::DarkGreen{0, 128, 0};
inline constexpr Color Color::Navy{0, 0, 128};
inline constexpr Color Color::Olive{128, 128, 0};
inline constexpr Color Color::Purple{128, 0, 128};
inline constexpr Color Color::Teal{0, 128, 128};
inline constexpr Color Color::Transparent{0, 0, 0, 0};
struct FColor
{
	SDL_FColor color;
	constexpr FColor() : color{1.0f, 1.0f, 1.0f, 1.0f} {}
	constexpr FColor(float r, float g, float b, float a = SDL_ALPHA_OPAQUE_FLOAT)
	{
		color.r = r;
		color.g = g;
		color.b = b;
		color.a = a;
	}
	constexpr operator SDL_FColor *() { return &color; }
	constexpr operator const SDL_FColor *() const { return &color; }
};
template <typename T = SDL_Point, typename B = int> struct basic_Point
{
	T point;
	constexpr basic_Point() {}
	constexpr basic_Point(B x, B y)
	{
		point.x = x;
		point.y = y;
	}
	constexpr operator T *() { return &point; }
	constexpr operator const T *() const { return &point; }
};
using Point = basic_Point<>;
using FPoint = basic_Point<SDL_FPoint, float>;
struct FRect
{
	SDL_FRect rect;
	constexpr FRect() {}
	constexpr FRect(float x, float y, float w, float h)
	{
		rect.x = x;
		rect.y = y;
		rect.w = w;
		rect.h = h;
	}
	constexpr operator SDL_FRect *() { return &rect; }
	constexpr operator const SDL_FRect *() const { return &rect; }
};
struct Rect
{
	SDL_Rect rect;
	constexpr Rect() : rect{0, 0, 0, 0} {}
	constexpr Rect(int x, int y, int w, int h)
	{
		rect.x = x;
		rect.y = y;
		rect.w = w;
		rect.h = h;
	}
	constexpr operator SDL_Rect *() { return &rect; }
	constexpr operator const SDL_Rect *() const { return &rect; }
	FRect ToFRect() const
	{
		FRect fr;
		SDL_RectToFRect(&rect, &fr.rect);
		return fr;
	}
	bool operator==(const Rect &r) const { return SDL_RectsEqual(&rect, &r.rect); }
	bool isEmpty() const { return SDL_RectEmpty(&rect); }
	bool PointInRect(const Point &p) const { return SDL_PointInRect(p, &rect); }
	bool HasIntersection(const Rect &r) const { return SDL_HasRectIntersection(&rect, &r.rect); }
	Rect GetIntersection(const Rect &r) const
	{
		Rect result{0, 0, 0, 0};
		SDL_GetRectIntersection(&rect, &r.rect, &result.rect);
		return result;
	}
	Rect GetUnion(const Rect &r) const
	{
		Rect result{0, 0, 0, 0};
		SDL_GetRectUnion(&rect, &r.rect, &result.rect);
		return result;
	}
	bool GetLineIntersection(Point &p1, Point &p2) const
	{
		return SDL_GetRectAndLineIntersection(&rect, &p1.point.x, &p1.point.y, &p2.point.x, &p2.point.y);
	}
	static Rect GetEnclosingPoints(std::span<Point> points)
	{
		Rect result{0, 0, 0, 0};
		SDL_GetRectEnclosingPoints(*points.data(), static_cast<int>(points.size()), nullptr, &result.rect);
		return result;
	}
	static Rect GetEnclosingPoints(std::span<Point> points, const Rect &clip)
	{
		Rect result{0, 0, 0, 0};
		SDL_GetRectEnclosingPoints(*points.data(), static_cast<int>(points.size()), &clip.rect, &result.rect);
		return result;
	}
};

struct KeyCode
{
	Uint32 keycode;
	constexpr KeyCode(Uint32 k = 0) : keycode(k) {}
	constexpr KeyCode operator()(Uint32 k) const { return KeyCode{k}; }
	operator Uint32() const { return keycode; }
	constexpr auto operator<=>(const KeyCode &k) const = default;

	static constexpr Uint32 Escape = SDLK_ESCAPE;
	static constexpr Uint32 Return = SDLK_RETURN;
	static constexpr Uint32 Right = SDLK_RIGHT;
	static constexpr Uint32 Left = SDLK_LEFT;
	static constexpr Uint32 Down = SDLK_DOWN;
	static constexpr Uint32 Up = SDLK_UP;
};
inline constexpr KeyCode Keycode;

struct SDL
{
	bool init;
	SDL(SDL_InitFlags flags) { init = SDL_Init(flags); }
	~SDL() { SDL_Quit(); }
	static bool Init(SDL_InitFlags flags) { return SDL_Init(flags); }
	static bool InitSubSystem(SDL_InitFlags flags) { return SDL_InitSubSystem(flags); }
	static SDL_InitFlags WasInit(SDL_InitFlags flags) { return SDL_WasInit(flags); }
	/* Metadata */
	static bool SetAppMetadata(const std::string &appname, const std::string &appversion,
							   const std::string &appidentifier)
	{
		return SDL_SetAppMetadata(appname.c_str(), appversion.c_str(), appidentifier.c_str());
	}
	static bool SetAppMetadataProperty(const std::string &name, const std::string &value)
	{
		return SDL_SetAppMetadataProperty(name.c_str(), value.c_str());
	}
	std::string GetAppMetadataProperty(const std::string &name) { return SDL_GetAppMetadataProperty(name.c_str()); }

	/* Error */
	static std::string GetError()
	{
		std::string s = SDL_GetError();
		return s;
	}
	static void Log(const std::string &s) { SDL_Log("%s", s.c_str()); }
	static void Log(const char *s) { SDL_Log("%s", s); }
	template <typename... Args> static void Log(const char *fmt, Args... args) { SDL_Log(fmt, args...); }
	static void LogError() { SDL_Log("%s", SDL_GetError()); }
	template <typename... Args> static void LogError(int category, const char *fmt, Args... args)
	{
		SDL_LogError(category, fmt, args...);
	}

	/* Thread */
	static bool IsMainThread() { return SDL_IsMainThread(); }
	static bool RunOnMainThread(SDL_MainThreadCallback callback, void *userdata, bool wait_complete = true)
	{
		return SDL_RunOnMainThread(callback, userdata, wait_complete);
	}

	struct Clipboard
	{
		static std::string GetText()
		{
			auto text = SDL_GetClipboardText();
			if (text)
			{
				std::string result = text;
				SDL_free(text);
				return result;
			}
			return {};
		}
		static bool SetText(const std::string s) { return SDL_SetClipboardText(s.c_str()); }
	};

	struct WindowAndRenderer
	{
		bool success;
		SDL_Window *window;
		SDL_Renderer *renderer;
	};
	static WindowAndRenderer CreateWindowAndRenderer(const char *title, int width, int height,
													 SDL_WindowFlags window_flags)
	{
		WindowAndRenderer result;
		result.success =
			SDL_CreateWindowAndRenderer(title, width, height, window_flags, &result.window, &result.renderer);
		return result;
	}

	struct MouseState
	{
		SDL_MouseButtonFlags buttons;
		float x;
		float y;
		bool LeftButton() const { return buttons & SDL_BUTTON_LMASK; }
		bool RightButton() const { return buttons & SDL_BUTTON_RMASK; }
		bool MiddleButton() const { return buttons & SDL_BUTTON_MMASK; }
		bool X1Button() const { return buttons & SDL_BUTTON_X1MASK; }
		bool X2Button() const { return buttons & SDL_BUTTON_X2MASK; }
	};
	static MouseState GetMouseState()
	{
		MouseState result;
		result.buttons = SDL_GetMouseState(&result.x, &result.y);
		return result;
	};

	/* Display */
	struct Display
	{
		SDL_DisplayID ID;
		Display(SDL_DisplayID id) { ID = id; }
		operator SDL_DisplayID() const { return ID; }
		Rect GetBounds() const
		{
			Rect rect;
			SDL_GetDisplayBounds(ID, &rect.rect);
			return rect;
		}
		Rect GetUsableBounds() const
		{
			Rect rect;
			SDL_GetDisplayUsableBounds(ID, &rect.rect);
			return rect;
		}
		float GetContentScale() { return SDL_GetDisplayContentScale(ID); }

		static std::vector<Display> Gets()
		{
			int count;
			SDL_DisplayID *IDs = SDL_GetDisplays(&count);
			if (!IDs) return {};
			std::vector<Display> result{IDs, IDs + count};
			SDL_free(IDs);
			return result;
		}
	};

	struct PowerInfo
	{
		SDL_PowerState state;
		int seconds;
		int percent;
		explicit operator bool() const { return state != SDL_POWERSTATE_ERROR; }
	};
	static PowerInfo GetPowerInfo()
	{
		PowerInfo info;
		info.state = SDL_GetPowerInfo(&info.seconds, &info.percent);
		return info;
	}

	template <typename... Args> static std::string asprintf(const char *fmt, Args... args)
	{
		char *buffer = nullptr;
		int length = SDL_asprintf(&buffer, fmt, args...);
		if (length < 0 || !buffer) return {};
		std::string result(buffer, static_cast<size_t>(length));
		SDL_free(buffer);
		return result;
	}

	/* FileSystem */
	static std::string GetBasePath()
	{
		const char *path = SDL_GetBasePath();
		return path ? std::string(path) : std::string{};
	}
	static bool RenamePath(const std::string &old_path, const std::string &new_path)
	{
		return SDL_RenamePath(old_path.c_str(), new_path.c_str());
	}
	static std::vector<std::string> GlobDirectory(const std::string &path, const std::string &pattern,
												  SDL_GlobFlags flags)
	{
		int count;
		char **buffer = SDL_GlobDirectory(path.c_str(), pattern.c_str(), flags, &count);
		if (!buffer) return {};
		if (count <= 0)
		{
			SDL_free(buffer);
			return {};
		}
		std::vector<std::string> vec;
		vec.reserve(static_cast<size_t>(count));
		for (int i = 0; i < count; i++) { vec.emplace_back(buffer[i]); }
		SDL_free(buffer);
		return vec;
	}

	static std::vector<Uint8> LoadFile(const std::string &file)
	{
		size_t datasize = 0;
		Uint8 *data = (Uint8 *)SDL_LoadFile(file.c_str(), &datasize);
		if (!data) return {};
		std::vector<Uint8> result(data, data + datasize);
		SDL_free(data);
		return result;
	}
	static bool SaveFile(const std::string &file, const void *data, size_t datasize)
	{
		return SDL_SaveFile(file.c_str(), data, datasize);
	}
	template <typename T> static bool SaveFile(const std::string &file, std::span<const T> data)
	{
		return SDL_SaveFile(file.c_str(), data.data(), data.size() * sizeof(T));
	}
};

struct Rand
{
	Uint64 state;
	Rand(Uint64 s = 1234567890) { state = s; }
	Sint32 rand(Sint32 n = 100) { return SDL_rand_r(&state, n); }
	float f() { return SDL_randf_r(&state); }
	Uint32 bits() { return SDL_rand_bits_r(&state); }
};

struct Stream
{
	SDL_IOStream *stream;
	bool success = false;
	Stream(const std::string &file, const char *mode) { stream = SDL_IOFromFile(file.c_str(), mode); }
	Stream(void *mem, size_t size) { stream = SDL_IOFromMem(mem, size); }
	Stream(const void *mem, size_t size, bool /* const_flag */ = true) { stream = SDL_IOFromConstMem(mem, size); }
	Stream() { stream = SDL_IOFromDynamicMem(); }
	explicit Stream(SDL_IOStream *s) { stream = s; }
	~Stream()
	{
		if (stream != nullptr) { SDL_CloseIO(stream); }
	}
	explicit operator bool() const { return stream != nullptr; }
	SDL_IOStream *get() const { return stream; }

	SDL_PropertiesID GetProperties() { return SDL_GetIOProperties(stream); }
	Sint64 GetSize() { return SDL_GetIOSize(stream); }
	SDL_IOStatus GetStatus() { return SDL_GetIOStatus(stream); }

	bool Flush() { return SDL_FlushIO(stream); }
	Sint64 Seek(Sint64 offset, SDL_IOWhence whence = SDL_IO_SEEK_SET) { return SDL_SeekIO(stream, offset, whence); }
	Sint64 Tell() { return SDL_TellIO(stream); }

	std::vector<Uint8> Read(size_t size)
	{
		std::vector<Uint8> vec(size);
		auto rs = SDL_ReadIO(stream, vec.data(), size);
		vec.resize(rs);
		return vec;
	}
	size_t ReadInto(void *ptr, size_t size) { return SDL_ReadIO(stream, ptr, size); }
	Sint8 ReadS8()
	{
		Sint8 value;
		success = SDL_ReadS8(stream, &value);
		return value;
	}
	Sint16 ReadS16BE()
	{
		Sint16 value;
		success = SDL_ReadS16BE(stream, &value);
		return value;
	}
	Sint16 ReadS16LE()
	{
		Sint16 value;
		success = SDL_ReadS16LE(stream, &value);
		return value;
	}
	Sint32 ReadS32BE()
	{
		Sint32 value;
		success = SDL_ReadS32BE(stream, &value);
		return value;
	}
	Sint32 ReadS32LE()
	{
		Sint32 value;
		success = SDL_ReadS32LE(stream, &value);
		return value;
	}
	Sint64 ReadS64BE()
	{
		Sint64 value;
		success = SDL_ReadS64BE(stream, &value);
		return value;
	}
	Sint64 ReadS64LE()
	{
		Sint64 value;
		success = SDL_ReadS64LE(stream, &value);
		return value;
	}
	Uint8 ReadU8()
	{
		Uint8 value;
		success = SDL_ReadU8(stream, &value);
		return value;
	}
	Uint16 ReadU16BE()
	{
		Uint16 value;
		success = SDL_ReadU16BE(stream, &value);
		return value;
	}
	Uint16 ReadU16LE()
	{
		Uint16 value;
		success = SDL_ReadU16LE(stream, &value);
		return value;
	}
	Uint32 ReadU32BE()
	{
		Uint32 value;
		success = SDL_ReadU32BE(stream, &value);
		return value;
	}
	Uint32 ReadU32LE()
	{
		Uint32 value;
		success = SDL_ReadU32LE(stream, &value);
		return value;
	}
	Uint64 ReadU64BE()
	{
		Uint64 value;
		success = SDL_ReadU64BE(stream, &value);
		return value;
	}
	Uint64 ReadU64LE()
	{
		Uint64 value;
		success = SDL_ReadU64LE(stream, &value);
		return value;
	}

	size_t Write(const void *ptr, size_t size) { return SDL_WriteIO(stream, ptr, size); }
	template <typename T> size_t Write(std::span<T> data)
	{
		return SDL_WriteIO(stream, data.data(), sizeof(T) * data.size());
	}

	bool WriteS8(Sint8 value) { return success = SDL_WriteS8(stream, value); }
	bool WriteS16BE(Sint16 value) { return success = SDL_WriteS16BE(stream, value); }
	bool WriteS16LE(Sint16 value) { return success = SDL_WriteS16LE(stream, value); }
	bool WriteS32BE(Sint32 value) { return success = SDL_WriteS32BE(stream, value); }
	bool WriteS32LE(Sint32 value) { return success = SDL_WriteS32LE(stream, value); }
	bool WriteS64BE(Sint64 value) { return success = SDL_WriteS64BE(stream, value); }
	bool WriteS64LE(Sint64 value) { return success = SDL_WriteS64LE(stream, value); }
	bool WriteU8(Uint8 value) { return success = SDL_WriteU8(stream, value); }
	bool WriteU16BE(Uint16 value) { return success = SDL_WriteU16BE(stream, value); }
	bool WriteU16LE(Uint16 value) { return success = SDL_WriteU16LE(stream, value); }
	bool WriteU32BE(Uint32 value) { return success = SDL_WriteU32BE(stream, value); }
	bool WriteU32LE(Uint32 value) { return success = SDL_WriteU32LE(stream, value); }
	bool WriteU64BE(Uint64 value) { return success = SDL_WriteU64BE(stream, value); }
	bool WriteU64LE(Uint64 value) { return success = SDL_WriteU64LE(stream, value); }

	template <typename... Args> size_t printf(const char *fmt, Args... args)
	{
		return SDL_IOprintf(stream, fmt, args...);
	}
};
/* need wrapper interface without Close (e.g., SDL_GetProcessOutput()).
 * don't assign this to Stream ptr because non virtual. */
struct TemporaryStream : Stream
{
	TemporaryStream(SDL_IOStream *s) : Stream(s) {}
	~TemporaryStream() { stream = nullptr; }
	TemporaryStream(TemporaryStream &s) : Stream(s.stream) {}
	TemporaryStream &operator=(TemporaryStream &s)
	{
		stream = s.stream;
		return *this;
	}
};

struct Properties : private noncopyable
{
	SDL_PropertiesID props;

	Properties() { props = SDL_CreateProperties(); }
	~Properties()
	{
		if (props) { SDL_DestroyProperties(props); }
	}

	operator SDL_PropertiesID() const { return props; }
	explicit operator bool() const { return props != 0; }

	// int GetNum() { return SDL_GetNumProperties(props); } version >= 3.6
	bool Has(const std::string &name) { return SDL_HasProperty(props, name.c_str()); }
	SDL_PropertyType GetType(const std::string &name) { return SDL_GetPropertyType(props, name.c_str()); }
	bool GetBoolean(const std::string &name, bool default_value = false)
	{
		return SDL_GetBooleanProperty(props, name.c_str(), default_value);
	}
	float GetFloat(const std::string &name, float default_value = 0.0f)
	{
		return SDL_GetFloatProperty(props, name.c_str(), default_value);
	}
	Sint64 GetNumber(const std::string &name, Sint64 default_value = 0)
	{
		return SDL_GetNumberProperty(props, name.c_str(), default_value);
	}
	void *GetPointer(const std::string &name, void *default_value = nullptr)
	{
		return SDL_GetPointerProperty(props, name.c_str(), default_value);
	}
	std::string GetString(const std::string &name, const std::string &default_value = {})
	{
		return {SDL_GetStringProperty(props, name.c_str(), default_value.c_str())};
	}

	bool SetString(const char *name, const std::string &value)
	{
		return SDL_SetStringProperty(props, name, value.c_str());
	}
	bool SetBoolean(const std::string &name, bool value) { return SDL_SetBooleanProperty(props, name.c_str(), value); }
	bool SetFloat(const std::string &name, float value) { return SDL_SetFloatProperty(props, name.c_str(), value); }
	bool SetNumber(const std::string &name, Sint64 value) { return SDL_SetNumberProperty(props, name.c_str(), value); }
	bool SetPointer(const std::string &name, void *value) { return SDL_SetPointerProperty(props, name.c_str(), value); }
	bool SetString(const std::string &name, const std::string &value)
	{
		return SDL_SetStringProperty(props, name.c_str(), value.c_str());
	}

	bool Lock() { return SDL_LockProperties(props); }
	void Unlock() { SDL_UnlockProperties(props); }
};

struct Process : private noncopyable
{
	SDL_Process *process;

	Process(const char *const *args, bool pipeStdio = true) { process = SDL_CreateProcess(args, pipeStdio); }
	explicit Process(SDL_PropertiesID props) { process = SDL_CreateProcessWithProperties(props); }
	~Process()
	{
		if (process) { SDL_DestroyProcess(process); }
	}

	explicit operator bool() const { return process != nullptr; }
	SDL_Process *get() const { return process; }

	std::string Read(size_t *dataSize = nullptr, int *exitCode = nullptr) const
	{
		size_t size = 0;
		void *data = SDL_ReadProcess(process, &size, exitCode);
		if (!data) return {};
		std::string result(static_cast<const char *>(data), size);
		SDL_free(data);
		if (dataSize) *dataSize = size;
		return result;
	}

	bool Wait(bool block = true, int *exitCode = nullptr) const { return SDL_WaitProcess(process, block, exitCode); }
	bool Kill(bool force = false) const { return SDL_KillProcess(process, force); }
	TemporaryStream Input() const { return TemporaryStream(SDL_GetProcessInput(process)); }
	TemporaryStream Output() const { return TemporaryStream(SDL_GetProcessOutput(process)); }
	SDL_PropertiesID GetProperties() const { return SDL_GetProcessProperties(process); }
	Uint64 Id() const
	{
		return static_cast<Uint64>(SDL_GetNumberProperty(GetProperties(), SDL_PROP_PROCESS_PID_NUMBER, 0));
	}
};

enum class PixelFormat : Uint32
{
	Unknown = 0,
	RGBA32 = SDL_PIXELFORMAT_RGBA32,
	RGB24 = SDL_PIXELFORMAT_RGB24,
	RGBA8888 = SDL_PIXELFORMAT_RGBA8888,
	ABGR8888 = SDL_PIXELFORMAT_ABGR8888,
	ARGB8888 = SDL_PIXELFORMAT_ARGB8888,
	BGR24 = SDL_PIXELFORMAT_BGR24,
};

struct Surface : private noncopyable
{
	SDL_Surface *surface;
	Surface(const std::string &file)
	{
#if SDL_IMAGE_MAJOR_VERSION == 3
		surface = IMG_Load(file.c_str());
#else
		surface = SDL_LoadSurface(file.c_str());
#endif
	}
	Surface(int width, int height, PixelFormat format)
	{
		surface = SDL_CreateSurface(width, height, static_cast<SDL_PixelFormat>(format));
	}
	Surface(int width, int height, PixelFormat format, void *pixels, int pitch)
	{
		surface = SDL_CreateSurfaceFrom(width, height, static_cast<SDL_PixelFormat>(format), pixels, pitch);
	}
	struct Duplicate
	{
	};
	Surface(const Surface &s, Duplicate) { surface = SDL_DuplicateSurface(s.surface); }
	Surface(const Surface &s, float angle) { surface = SDL_RotateSurface(s.surface, angle); }
	explicit Surface(SDL_Surface *s) { surface = s; }
	~Surface()
	{
		if (surface) { SDL_DestroySurface(surface); }
	}

	explicit operator bool() const { return surface; }
	SDL_Surface *get() const { return surface; }

	int GetWidth() const { return surface->w; }
	int GetHeight() const { return surface->h; }
	PixelFormat GetPixelFormat() const { return static_cast<PixelFormat>(surface->format); }
	int GetPitch() const { return surface->pitch; }
	void *GetPixels() { return surface->pixels; }

	bool Lock() { return SDL_LockSurface(surface); }
	void Unlock() { SDL_UnlockSurface(surface); }

	bool SaveBMP(const std::string &file) { return SDL_SaveBMP(surface, file.c_str()); }
	bool SavePNG(const std::string &file) { return SDL_SavePNG(surface, file.c_str()); }

	bool Clear(const FColor &c) { return SDL_ClearSurface(surface, c.color.r, c.color.g, c.color.b, c.color.a); }
	Color ReadPixel(const Point &p)
	{
		Color c;
		SDL_ReadSurfacePixel(surface, p.point.x, p.point.y, &c.color.r, &c.color.g, &c.color.b, &c.color.a);
		return c;
	}
	bool WritePixel(const Point &p, const Color &c)
	{
		return SDL_WriteSurfacePixel(surface, p.point.x, p.point.y, c.color.r, c.color.g, c.color.b, c.color.a);
	}
	bool Fill(const Color &c) { return SDL_FillSurfaceRect(surface, nullptr, c); }
	bool FillRect(const Rect &r, const Color &c) { return SDL_FillSurfaceRect(surface, &r.rect, c); }
	bool FillRects(std::span<const Rect> rects, const Color &c)
	{
		return SDL_FillSurfaceRects(surface, *rects.data(), static_cast<int>(rects.size()), c);
	}
	bool Flip(SDL_FlipMode flip) { return SDL_FlipSurface(surface, flip); }
	bool BlitFrom(const Surface &src) { return SDL_BlitSurface(src.surface, nullptr, surface, nullptr); }
	bool BlitFrom(const Surface &src, const Rect &srcRect, const Rect &dstRect = {0, 0, 0, 0})
	{
		return SDL_BlitSurface(src.surface, &srcRect.rect, surface, &dstRect.rect);
	}
	bool BlitTo(const Surface &dst) { return SDL_BlitSurface(surface, nullptr, dst.surface, nullptr); }
	bool BlitTo(const Surface &dst, const Rect &srcRect, const Rect &dstRect = {0, 0, 0, 0})
	{
		return SDL_BlitSurface(surface, &srcRect.rect, dst.surface, &dstRect.rect);
	}
	bool BlitScaledFrom(const Surface &src, const Rect &srcRect, const Rect &dstRect,
						SDL_ScaleMode scaleMode = SDL_SCALEMODE_LINEAR)
	{
		return SDL_BlitSurfaceScaled(src.surface, &srcRect.rect, surface, &dstRect.rect, scaleMode);
	}
	bool StretchFrom(const Surface &src, const Rect &srcRect, const Rect &dstRect,
					 SDL_ScaleMode scaleMode = SDL_SCALEMODE_LINEAR)
	{
		return SDL_StretchSurface(src.surface, &srcRect.rect, surface, &dstRect.rect, scaleMode);
	}
};
/* need wrapper interface without Destory (e.g., SDL_GetWindowSurface).
 * don't assign this to Surface ptr because non virtual. */
struct TemporarySurface : Surface
{
	TemporarySurface(SDL_Surface *s) : Surface(s) {}
	~TemporarySurface() { surface = nullptr; }
	TemporarySurface(TemporarySurface &s) : Surface(s.surface) {}
	TemporarySurface &operator=(TemporarySurface &s)
	{
		surface = s.surface;
		return *this;
	}
};

struct Window : private noncopyable
{
	SDL_Window *window;
	Window(const std::string &title, int w, int h, SDL_WindowFlags flags)
	{
		window = SDL_CreateWindow(title.c_str(), w, h, flags);
	}
	explicit Window(SDL_Window *w) { window = w; }
	~Window()
	{
		if (window) { SDL_DestroyWindow(window); }
	}

	explicit operator bool() const { return window; }
	SDL_Window *get() const { return window; }

	SDL_WindowID GetID() const { return SDL_GetWindowID(window); }
	SDL_WindowFlags GetFlags() { return SDL_GetWindowFlags(window); }
	std::string GetTitle() { return SDL_GetWindowTitle(window); }
	bool SetTitle(const std::string &title) { return SDL_SetWindowTitle(window, title.c_str()); }
	bool SetIcon(Surface &icon) { return SDL_SetWindowIcon(window, icon.surface); }
	TemporarySurface GetSurface() { return TemporarySurface(SDL_GetWindowSurface(window)); }

	auto GetPosition()
	{
		std::pair<int, int> pos;
		SDL_GetWindowPosition(window, &pos.first, &pos.second);
		return pos;
	}
	auto GetSize()
	{
		std::pair<int, int> size;
		SDL_GetWindowSize(window, &size.first, &size.second);
		return size;
	}
	auto GetSizeInPixels()
	{
		std::pair<int, int> size;
		SDL_GetWindowSizeInPixels(window, &size.first, &size.second);
		return size;
	}
	bool SetSize(int w, int h) { return SDL_SetWindowSize(window, w, h); }
	bool SetResizable(bool resizable) { return SDL_SetWindowResizable(window, resizable); }

	bool Show() { return SDL_ShowWindow(window); }
	bool Hide() { return SDL_HideWindow(window); }
	bool StartTextInput() { return SDL_StartTextInput(window); }
	bool StopTextInput() { return SDL_StopTextInput(window); }
	bool Maximize() { return SDL_MaximizeWindow(window); }
	bool Minimize() { return SDL_MinimizeWindow(window); }
	bool Restore() { return SDL_RestoreWindow(window); }
	bool Raise() { return SDL_RaiseWindow(window); }
	bool IsFullscreen() const { return (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0; }
	bool SetFullscreen(bool fullscreen) { return SDL_SetWindowFullscreen(window, fullscreen); }
	void WarpMouse(float x, float y) { SDL_WarpMouseInWindow(window, x, y); }
};

struct ScaleMode
{
	static constexpr SDL_ScaleMode Nearest = SDL_SCALEMODE_NEAREST;
	static constexpr SDL_ScaleMode Linear = SDL_SCALEMODE_LINEAR;
	static constexpr SDL_ScaleMode PixelArt = SDL_SCALEMODE_PIXELART;
};
struct BlendMode
{
	static constexpr SDL_BlendMode None = SDL_BLENDMODE_NONE;
	static constexpr SDL_BlendMode Blend = SDL_BLENDMODE_BLEND;
	static constexpr SDL_BlendMode Add = SDL_BLENDMODE_ADD;
	static constexpr SDL_BlendMode Mod = SDL_BLENDMODE_MOD;
};

struct Renderer : private noncopyable
{
	struct Texture : private noncopyable
	{
		struct Access
		{
			static constexpr SDL_TextureAccess Static = SDL_TEXTUREACCESS_STATIC;
			static constexpr SDL_TextureAccess Streaming = SDL_TEXTUREACCESS_STREAMING;
			static constexpr SDL_TextureAccess Target = SDL_TEXTUREACCESS_TARGET;
		};

		SDL_Texture *texture;
		Texture(const Renderer &renderer, PixelFormat format, SDL_TextureAccess access, int w, int h)
		{
			texture = SDL_CreateTexture(renderer.renderer, static_cast<SDL_PixelFormat>(format), access, w, h);
		}
		Texture(const Renderer &renderer, const Surface &surface)
		{
			texture = SDL_CreateTextureFromSurface(renderer.renderer, surface.surface);
		}
		Texture(const Renderer &renderer, SDL_Surface *surface)
		{
			texture = SDL_CreateTextureFromSurface(renderer.renderer, surface);
		}
		explicit Texture(SDL_Texture *t) { texture = t; }
		~Texture()
		{
			if (texture) { SDL_DestroyTexture(texture); }
		}
		explicit operator bool() const { return texture; }
		SDL_Texture *get() const { return texture; }
		auto GetSize()
		{
			std::pair<float, float> size;
			SDL_GetTextureSize(texture, &size.first, &size.second);
			return size;
		}
		int GetWidth() const { return texture->w; }
		int GetHeight() const { return texture->h; }
		SDL_BlendMode GetBlendMode()
		{
			SDL_BlendMode mode;
			SDL_GetTextureBlendMode(texture, &mode);
			return mode;
		}
		SDL_ScaleMode GetScaleMode()
		{
			SDL_ScaleMode mode;
			SDL_GetTextureScaleMode(texture, &mode);
			return mode;
		}
		bool SetScaleMode(SDL_ScaleMode mode) { return SDL_SetTextureScaleMode(texture, mode); }
		bool SetBlendMode(SDL_BlendMode mode) { return SDL_SetTextureBlendMode(texture, mode); }
		bool SetColorMod(const Color &c) { return SDL_SetTextureColorMod(texture, c.color.r, c.color.g, c.color.b); }
		bool SetColorMod(Uint8 r, Uint8 g, Uint8 b) { return SDL_SetTextureColorMod(texture, r, g, b); }
		bool Update(const void *pixels, int pitch) { return SDL_UpdateTexture(texture, nullptr, pixels, pitch); }
		bool Update(const Rect &rect, const void *pixels, int pitch)
		{
			return SDL_UpdateTexture(texture, &rect.rect, pixels, pitch);
		}
	};

	SDL_Renderer *renderer;
	Renderer(const Window &window, const std::string &name = {})
	{
		renderer = SDL_CreateRenderer(window.window, name.empty() ? nullptr : name.c_str());
	}
	explicit Renderer(SDL_Renderer *r) { renderer = r; }
	~Renderer()
	{
		if (renderer) { SDL_DestroyRenderer(renderer); }
	}
	explicit operator bool() const { return renderer; }
	SDL_Renderer *get() const { return renderer; }

	bool ResetTarget() { return SDL_SetRenderTarget(renderer, nullptr); }
	bool SetTarget(const Texture &texture) { return SDL_SetRenderTarget(renderer, texture.texture); }

	bool ConvertEventToRenderCoordinates(SDL_Event *event)
	{
		return SDL_ConvertEventToRenderCoordinates(renderer, event);
	}

	std::optional<SDL3::Rect> GetClipRect()
	{
		if (!SDL_RenderClipEnabled(renderer)) return std::nullopt;
		SDL3::Rect r;
		if (!SDL_GetRenderClipRect(renderer, &r.rect)) return std::nullopt;
		return {r};
	}
	bool SetClipRect(const SDL3::Rect &r) { return SDL_SetRenderClipRect(renderer, &r.rect); }
	bool ResetClipRect() { return SDL_SetRenderClipRect(renderer, nullptr); }
	struct [[nodiscard]] ClipGuard : private noncopyable
	{
		Renderer &r;
		std::optional<SDL3::Rect> prev;
		explicit ClipGuard(Renderer &r_, const SDL3::Rect &rect) : r(r_)
		{
			prev = r.GetClipRect();
			r.SetClipRect(rect);
		}
		~ClipGuard()
		{
			if (prev) { r.SetClipRect(*prev); }
			else
			{
				r.ResetClipRect();
			}
		}
	};
	ClipGuard EnterClip(const SDL3::Rect &rect) { return ClipGuard{*this, rect}; };

	bool SetViewport(const SDL3::Rect &r) { return SDL_SetRenderViewport(renderer, &r.rect); }
	bool ResetViewport() { return SDL_SetRenderViewport(renderer, nullptr); }
	auto GetOutputSize()
	{
		std::pair<int, int> size;
		SDL_GetRenderOutputSize(renderer, &size.first, &size.second);
		return size;
	}
	bool SetVSync(int vsync) { return SDL_SetRenderVSync(renderer, vsync); }
	bool SetDrawBlendMode(SDL_BlendMode mode) { return SDL_SetRenderDrawBlendMode(renderer, mode); }
	bool SetDefaultTextureScaleMode(SDL_ScaleMode mode) { return SDL_SetDefaultTextureScaleMode(renderer, mode); }

	bool Clear() { return SDL_RenderClear(renderer); }
	bool Clear(const Color &c)
	{
		SetDrawColor(c);
		return SDL_RenderClear(renderer);
	}
	bool Present() { return SDL_RenderPresent(renderer); }
	bool SetDrawColor(const Color &c)
	{
		return SDL_SetRenderDrawColor(renderer, c.color.r, c.color.g, c.color.b, c.color.a);
	}
	bool SetDrawFColor(const FColor &c)
	{
		return SDL_SetRenderDrawColorFloat(renderer, c.color.r, c.color.g, c.color.b, c.color.a);
	}

	SDL_Surface *ReadPixels() { return SDL_RenderReadPixels(renderer, nullptr); }
	SDL_Surface *ReadPixels(const SDL3::Rect &rect) { return SDL_RenderReadPixels(renderer, &rect.rect); }
	bool Point(FPoint point) { return SDL_RenderPoint(renderer, point.point.x, point.point.y); }
	bool Line(FPoint a, FPoint b) { return SDL_RenderLine(renderer, a.point.x, a.point.y, b.point.x, b.point.y); }
	bool Lines(std::span<const FPoint> points)
	{
		return SDL_RenderLines(renderer, *points.data(), static_cast<int>(points.size()));
	}
	bool Rect(const FRect &rect) { return SDL_RenderRect(renderer, &rect.rect); }
	bool Rect(const SDL3::Rect &rect) { return Rect(rect.ToFRect()); }
	bool FillRect(const FRect &rect) { return SDL_RenderFillRect(renderer, &rect.rect); }
	bool FillRect(const SDL3::Rect &rect) { return FillRect(rect.ToFRect()); }
	bool RenderTexture(const Texture &texture)
	{
		return SDL_RenderTexture(renderer, texture.texture, nullptr, nullptr);
	}
	bool RenderTexture(const Texture &texture, const FRect &srcrect, const FRect &dstrect)
	{
		return SDL_RenderTexture(renderer, texture.texture, &srcrect.rect, &dstrect.rect);
	}
	bool RenderTextureWithSrcRect(const Texture &texture, const FRect &srcrect)
	{
		return SDL_RenderTexture(renderer, texture.texture, &srcrect.rect, nullptr);
	}
	bool RenderTextureWithDstRect(const Texture &texture, const FRect &dstrect)
	{
		return SDL_RenderTexture(renderer, texture.texture, nullptr, &dstrect.rect);
	}
	bool RenderTextureRotated(const Texture &texture, const FRect &srcrect, const FRect &dstrect, double angle,
							  const SDL_FPoint *center = nullptr, SDL_FlipMode flip = SDL_FLIP_NONE)
	{
		return SDL_RenderTextureRotated(renderer, texture.texture, &srcrect.rect, &dstrect.rect, angle, center, flip);
	}
	bool DebugText(float x, float y, const std::string &str)
	{
		return SDL_RenderDebugText(renderer, x, y, str.c_str());
	}

	/* Driver */
	static int GetNumDrivers() { return SDL_GetNumRenderDrivers(); }
	static std::string GetDriver(int index) { return SDL_GetRenderDriver(index); }
	static std::vector<std::string> GetDrivers()
	{
		int drivers = SDL_GetNumRenderDrivers();
		std::vector<std::string> result;
		result.reserve(static_cast<size_t>(drivers));
		for (int i = 0; i < drivers; i++) { result.emplace_back(SDL_GetRenderDriver(i)); }
		return result;
	}
};
using Texture = Renderer::Texture;

struct Cursor : private noncopyable
{
	SDL_Cursor *cursor;
	Cursor(const Uint8 *data, const Uint8 *mask, int w, int h, int hot_x, int hot_y)
	{
		cursor = SDL_CreateCursor(data, mask, w, h, hot_x, hot_y);
	}
	Cursor(SDL_SystemCursor id) { cursor = SDL_CreateSystemCursor(id); }
	Cursor(Surface &surface, int hot_x, int hot_y) { cursor = SDL_CreateColorCursor(surface.surface, hot_x, hot_y); }
	explicit Cursor(SDL_Cursor *c) { cursor = c; }
	~Cursor()
	{
		if (cursor) { SDL_DestroyCursor(cursor); }
	}

	explicit operator bool() const { return cursor; }
	SDL_Cursor *get() const { return cursor; }

	bool Set() { return SDL_SetCursor(cursor); }
	static bool Reset() { return SDL_SetCursor(SDL_GetDefaultCursor()); }
	static bool Show() { return SDL_ShowCursor(); }
	static bool Hide() { return SDL_HideCursor(); }
	static bool Visible() { return SDL_CursorVisible(); }
};

struct Gamepad : noncopyable
{
	SDL_Gamepad *gamepad = nullptr;
	Gamepad(SDL_JoystickID instance_id) { gamepad = SDL_OpenGamepad(instance_id); }
	~Gamepad()
	{
		if (gamepad) { SDL_CloseGamepad(gamepad); }
	}
	explicit operator bool() const { return gamepad != nullptr; }
	SDL_Gamepad *get() const { return gamepad; }

	bool Connected() const { return SDL_GamepadConnected(gamepad); }
	SDL_JoystickID GetID() const { return SDL_GetGamepadID(gamepad); }
	SDL::PowerInfo GetPowerInfo() const
	{
		SDL::PowerInfo info;
		info.state = SDL_GetGamepadPowerInfo(gamepad, &info.percent);
		return info;
	}
	Sint16 GetAxis(SDL_GamepadAxis axis) const { return SDL_GetGamepadAxis(gamepad, axis); }
	bool GetButton(SDL_GamepadButton button) const { return SDL_GetGamepadButton(gamepad, button); }

	bool SetPlayerIndex(int player_index) { return SDL_SetGamepadPlayerIndex(gamepad, player_index); }

	static std::vector<SDL_JoystickID> Gets()
	{
		int count = 0;
		auto buf = SDL_GetGamepads(&count);
		if (buf == NULL) return {};
		std::vector<SDL_JoystickID> result(buf, buf + count);
		SDL_free(buf);
		return result;
	}
};
} // namespace SDL3
