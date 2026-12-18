// SPDX-License-Identifier: Zlib
// Copyright (c) 2026 Silica (https://github.com/Silica/SDL3-wrapper)
// Distributed under the zlib License (See accompanying file LICENSE or SDL3.h)

#pragma once

#include "SDL3.h"

#include <SDL3_ttf/SDL_ttf.h>

#include <string_view>

namespace SDL3
{
namespace TTF
{
struct Init
{
	bool init;
	Init() { init = TTF_Init(); }
	~Init() { TTF_Quit(); }
	explicit operator bool() const { return init; }
};
enum class Style : TTF_FontStyleFlags
{
	Normal = TTF_STYLE_NORMAL,
	Bold = TTF_STYLE_BOLD,
	Italic = TTF_STYLE_ITALIC,
	Underline = TTF_STYLE_UNDERLINE,
	Strikethrough = TTF_STYLE_STRIKETHROUGH,
};
struct Font : private noncopyable
{
	TTF_Font *font;
	Font(const std::string &file, float ptsize) { font = TTF_OpenFont(file.c_str(), ptsize); }
	~Font() { TTF_CloseFont(font); }
	Font(const Font &f) { font = TTF_CopyFont(f.font); }

	explicit operator bool() const { return font; }
	TTF_Font *get() const { return font; }

	int GetHeight() const { return TTF_GetFontHeight(font); }
	int GetLineSkip() const { return TTF_GetFontLineSkip(font); }
	float GetSize() const { return TTF_GetFontSize(font); }
	TTF_FontStyleFlags GetStyle() const { return TTF_GetFontStyle(font); }
	int GetWeight() const { return TTF_GetFontWeight(font); }

	bool HasGlyph(Uint32 ch) const { return TTF_FontHasGlyph(font, ch); }

	SDL_Surface *RenderTextSolid(std::string_view text, const Color &fg)
	{
		return TTF_RenderText_Solid(font, text.data(), text.size(), fg.color);
	}
	SDL_Surface *RenderTextBlended(std::string_view text, const Color &fg)
	{
		return TTF_RenderText_Blended(font, text.data(), text.size(), fg.color);
	}

	bool SetDirection(TTF_Direction direction) { return TTF_SetFontDirection(font, direction); }
	void SetHinting(TTF_HintingFlags hinting) { TTF_SetFontHinting(font, hinting); }
	void SetKerning(bool enabled) { TTF_SetFontKerning(font, enabled); }
	bool SetLanguage(const char *language_bcp47) { return TTF_SetFontLanguage(font, language_bcp47); }
	void SetLineSkip(int lineskip) { TTF_SetFontLineSkip(font, lineskip); }
	bool SetOutline(int outline) { return TTF_SetFontOutline(font, outline); }
	bool SetScript(Uint32 script) { return TTF_SetFontScript(font, script); }
	bool SetSDF(bool enabled) { return TTF_SetFontSDF(font, enabled); }
	bool SetSize(float ptsize) { return TTF_SetFontSize(font, ptsize); }
	bool SetFontSizeDPI(float ptsize, int hdpi, int vdpi) { return TTF_SetFontSizeDPI(font, ptsize, hdpi, vdpi); }
	void SetStyle(Style style) { TTF_SetFontStyle(font, static_cast<TTF_FontStyleFlags>(style)); }
	void SetFontWrapAlignment(TTF_HorizontalAlignment align) { TTF_SetFontWrapAlignment(font, align); }

	bool MeasureString(std::string_view text, int max_width, int *measured_width, size_t *measured_length)
	{
		return TTF_MeasureString(font, text.data(), text.size(), max_width, measured_width, measured_length);
	}
	struct Measure
	{
		bool success;
		int width;
		size_t length;
		explicit operator bool() const { return success; }
	};
	Measure MeasureString(std::string_view text, int max_width = 0)
	{
		Measure measure;
		measure.success = TTF_MeasureString(font, text.data(), text.size(), max_width, &measure.width, &measure.length);
		return measure;
	}
};
struct RenderTextSolid : Surface
{
	RenderTextSolid(const Font &font, std::string_view text, const Color &fg)
		: Surface(TTF_RenderText_Solid(font.font, text.data(), text.size(), fg.color))
	{
	}
	RenderTextSolid(const Font &font, std::string_view text, const Color &fg, int wrap_width)
		: Surface(TTF_RenderText_Solid_Wrapped(font.font, text.data(), text.size(), fg.color, wrap_width))
	{
	}
};
struct RenderTextBlended : Surface
{
	RenderTextBlended(const Font &font, std::string_view text, const Color &fg)
		: Surface(TTF_RenderText_Blended(font.font, text.data(), text.size(), fg.color))
	{
	}
	RenderTextBlended(const Font &font, std::string_view text, const Color &fg, int wrap_width)
		: Surface(TTF_RenderText_Blended_Wrapped(font.font, text.data(), text.size(), fg.color, wrap_width))
	{
	}
};

struct RendererTextEngine : private noncopyable
{
	TTF_TextEngine *engine;
	RendererTextEngine(const Renderer &renderer) { engine = TTF_CreateRendererTextEngine(renderer.renderer); }
	~RendererTextEngine() { TTF_DestroyRendererTextEngine(engine); }
};
struct SurfaceTextEngine : private noncopyable
{
	TTF_TextEngine *engine;
	SurfaceTextEngine() { engine = TTF_CreateSurfaceTextEngine(); }
	~SurfaceTextEngine() { TTF_DestroySurfaceTextEngine(engine); }
};

struct Text : private noncopyable
{
	TTF_Text *text;
	Text(TTF_Text *t) { text = t; }
	~Text() { TTF_DestroyText(text); }

	explicit operator bool() const { return text; }
	TTF_Text *get() const { return text; }

	bool SetString(std::string_view str) { return TTF_SetTextString(text, str.data(), str.size()); }
	bool AppendString(std::string_view str) { return TTF_AppendTextString(text, str.data(), str.size()); }
	bool InsertString(int offset, std::string_view str)
	{
		return TTF_InsertTextString(text, offset, str.data(), str.size());
	}
	bool DeleteString(int offset, int length = -1) { return TTF_DeleteTextString(text, offset, length); }

	bool SetColor(const Color &c) { return TTF_SetTextColor(text, c.color.r, c.color.g, c.color.b, c.color.a); }
	bool SetColor(Uint8 r, Uint8 g, Uint8 b, Uint8 a = SDL_ALPHA_OPAQUE) { return TTF_SetTextColor(text, r, g, b, a); }
	bool SetFColor(const FColor &c) { return TTF_SetTextColorFloat(text, c.color.r, c.color.g, c.color.b, c.color.a); }
	bool SetFColor(float r, float g, float b, float a = SDL_ALPHA_OPAQUE_FLOAT)
	{
		return TTF_SetTextColorFloat(text, r, g, b, a);
	}

	bool SetDirection(TTF_Direction direction) { return TTF_SetTextDirection(text, direction); }
	// bool TTF_SetTextEngine(TTF_Text *text, TTF_TextEngine *engine);
	bool SetFont(TTF_Font *font) { return TTF_SetTextFont(text, font); }
	bool SetPosition(int x, int y) { return TTF_SetTextPosition(text, x, y); }
	bool SetScript(Uint32 script) { return TTF_SetTextScript(text, script); }
	bool SetWrapWhitespaceVisible(bool visible) { return TTF_SetTextWrapWhitespaceVisible(text, visible); }
	bool SetWrapWidth(int wrap_width) { return TTF_SetTextWrapWidth(text, wrap_width); }
	bool Update() { return TTF_UpdateText(text); }
};
struct RendererText : Text
{
	RendererText(const RendererTextEngine &engine, const Font &font, std::string_view tx)
		: Text(TTF_CreateText(engine.engine, font.font, tx.data(), tx.size()))
	{
	}
	bool Draw(float x, float y) { return TTF_DrawRendererText(text, x, y); }
	bool DrawText(std::string_view string, float x, float y)
	{
		TTF_SetTextString(text, string.data(), string.size());
		return TTF_DrawRendererText(text, x, y);
	}
};
struct SurfaceText : Text
{
	SurfaceText(const SurfaceTextEngine &engine, const Font &font, std::string_view tx)
		: Text(TTF_CreateText(engine.engine, font.font, tx.data(), tx.size()))
	{
	}
	bool DrawSurface(int x, int y, const Surface &surface) { return TTF_DrawSurfaceText(text, x, y, surface.surface); }
};
} // namespace TTF
} // namespace SDL3
