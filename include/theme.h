#pragma once

#include "SDL3-wrapper/SDL3.h"

struct Theme
{
	static constexpr SDL3::Color BackGround{0xFFFDF6E3};
	static constexpr SDL3::Color Text{0xFF657B83};
	static constexpr SDL3::Color FocusedText{0xFF586E75};
	static constexpr SDL3::Color FocusedTextBackGround{0xFFEEE8D5};
	static constexpr SDL3::Color ActivePanelBackGround{0xFFF0F5F8};
	static constexpr SDL3::Color DisabledText{0xFF93A1A1};
	static constexpr SDL3::Color FocusAccent{0xFF268BD2};
};
