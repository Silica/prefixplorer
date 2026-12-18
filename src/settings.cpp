#include "settings.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <limits>
#include <string_view>
#include <system_error>
#include <utility>

namespace config
{
namespace
{
std::string_view Trim(std::string_view text)
{
	constexpr std::string_view spaces = " \t\r\n";
	const auto first = text.find_first_not_of(spaces);
	if (first == std::string_view::npos) return {};
	const auto last = text.find_last_not_of(spaces);
	return text.substr(first, last - first + 1);
}

template <typename T> bool Parse(std::string_view text, T &out)
{
	if (text.empty()) return false;
	const char *begin = text.data();
	const char *end = begin + text.size();
	T value{};
	const auto result = std::from_chars(begin, end, value);
	if (result.ec != std::errc{} || result.ptr != end) return false;
	out = value;
	return true;
}

bool ParseBool(std::string_view text, bool &out)
{
	if (text == "1" || text == "true" || text == "yes" || text == "on")
	{
		out = true;
		return true;
	}
	if (text == "0" || text == "false" || text == "no" || text == "off")
	{
		out = false;
		return true;
	}
	return false;
}
} // namespace

void Settings::Normalize()
{
	fontSize = std::clamp(fontSize, 1, 72);
	windowWidth = std::max(320, windowWidth);
	windowHeight = std::max(240, windowHeight);
	minPanelHeight = std::clamp(minPanelHeight, 1, windowHeight);
	// 実際の表示(AppLayout::DividerY)と同じ上限で丸め、設定値と表示を一致させる。
	const int bottomPanelMax = std::max(minPanelHeight, windowHeight - minPanelHeight);
	bottomPanelY = std::clamp(bottomPanelY, minPanelHeight, bottomPanelMax);
	lineGap = std::max(0, lineGap);
	minLineHeight = std::max(1, minLineHeight);
	fallbackLineHeight = std::max(1, fallbackLineHeight);
	padding = std::max(0, padding);
	tabBarPadding = std::max(0, tabBarPadding);
	tabBarMinHeight = std::max(1, tabBarMinHeight);
	statusPadding = std::max(0, statusPadding);
	statusMinHeight = std::max(1, statusMinHeight);
	statusFallbackHeight = std::max(1, statusFallbackHeight);
	menuItemPadding = std::max(0, menuItemPadding);
	menuMinItemHeight = std::max(1, menuMinItemHeight);
	menuFallbackItemHeight = std::max(1, menuFallbackItemHeight);
	filerHeaderExtra = std::max(0, filerHeaderExtra);
	filerNameInset = std::max(0, filerNameInset);
	filerRightInset = std::max(0, filerRightInset);
	filerSizeColumnWidth = std::max(0, filerSizeColumnWidth);
	filerDateColumnWidth = std::max(0, filerDateColumnWidth);
	filerTypeColumnWidth = std::max(0, filerTypeColumnWidth);
	filerDetailsMinWidth = std::max(1, filerDetailsMinWidth);
	filerHeaderTextInsetY = std::max(0, filerHeaderTextInsetY);
	filerRowTextInsetY = std::max(0, filerRowTextInsetY);
	tabWidth = std::clamp<std::size_t>(tabWidth, 1, 16);
	sessionAutoSaveIntervalMs = std::clamp<std::size_t>(sessionAutoSaveIntervalMs, 100, 3600000);
	if (!std::isfinite(gamepadMouseSensitivity)) gamepadMouseSensitivity = 1.0f;
	gamepadMouseSensitivity = std::clamp(gamepadMouseSensitivity, 0.0f, 10.0f);
	// イテレータの差に収まる範囲に制限する。
	outputLineLimit = std::clamp<std::size_t>(outputLineLimit, 1,
											  static_cast<std::size_t>(std::numeric_limits<std::ptrdiff_t>::max()));
	editorMaxFileBytes = std::max<std::size_t>(1, editorMaxFileBytes);
}

bool Load(Settings &settings, const std::filesystem::path &path)
{
	std::ifstream file(path);
	if (!file) return false;
	std::string raw;
	while (std::getline(file, raw))
	{
		if (const auto comment = raw.find('#'); comment != std::string::npos) raw.erase(comment);
		const auto separator = raw.find('=');
		if (separator == std::string::npos) continue;
		const auto key = Trim(std::string_view(raw).substr(0, separator));
		const auto value = Trim(std::string_view(raw).substr(separator + 1));
		if (key.empty()) continue;

		if (key == "font_file")
		{
			if (!value.empty()) settings.fontFile = std::string(value);
		}
		else if (key == "font_size") Parse(value, settings.fontSize);
		else if (key == "window_width") Parse(value, settings.windowWidth);
		else if (key == "window_height") Parse(value, settings.windowHeight);
		else if (key == "bottom_panel_y") Parse(value, settings.bottomPanelY);
		else if (key == "min_panel_height") Parse(value, settings.minPanelHeight);
		else if (key == "line_gap") Parse(value, settings.lineGap);
		else if (key == "min_line_height") Parse(value, settings.minLineHeight);
		else if (key == "fallback_line_height") Parse(value, settings.fallbackLineHeight);
		else if (key == "padding") Parse(value, settings.padding);
		else if (key == "tab_bar_padding") Parse(value, settings.tabBarPadding);
		else if (key == "tab_bar_min_height") Parse(value, settings.tabBarMinHeight);
		else if (key == "status_padding") Parse(value, settings.statusPadding);
		else if (key == "status_min_height") Parse(value, settings.statusMinHeight);
		else if (key == "status_fallback_height") Parse(value, settings.statusFallbackHeight);
		else if (key == "menu_item_padding") Parse(value, settings.menuItemPadding);
		else if (key == "menu_min_item_height") Parse(value, settings.menuMinItemHeight);
		else if (key == "menu_fallback_item_height") Parse(value, settings.menuFallbackItemHeight);
		else if (key == "filer_header_extra") Parse(value, settings.filerHeaderExtra);
		else if (key == "filer_name_inset") Parse(value, settings.filerNameInset);
		else if (key == "filer_right_inset") Parse(value, settings.filerRightInset);
		else if (key == "filer_size_column_width") Parse(value, settings.filerSizeColumnWidth);
		else if (key == "filer_date_column_width") Parse(value, settings.filerDateColumnWidth);
		else if (key == "filer_type_column_width") Parse(value, settings.filerTypeColumnWidth);
		else if (key == "filer_details_min_width") Parse(value, settings.filerDetailsMinWidth);
		else if (key == "filer_header_text_inset_y") Parse(value, settings.filerHeaderTextInsetY);
		else if (key == "filer_row_text_inset_y") Parse(value, settings.filerRowTextInsetY);
		else if (key == "text_cache_entries") Parse(value, settings.textCacheMaxEntries);
		else if (key == "text_cache_bytes") Parse(value, settings.textCacheMaxBytes);
		else if (key == "undo_limit") Parse(value, settings.undoLimit);
		else if (key == "undo_byte_limit") Parse(value, settings.undoByteLimit);
		else if (key == "tab_width") Parse(value, settings.tabWidth);
		else if (key == "output_line_limit") Parse(value, settings.outputLineLimit);
		else if (key == "editor_max_file_bytes") Parse(value, settings.editorMaxFileBytes);
		else if (key == "text_encoding") ParseTextEncoding(value, settings.textEncoding);
		else if (key == "session_file")
		{
			if (!value.empty()) settings.sessionFile = std::string(value);
		}
		else if (key == "session_autosave") ParseBool(value, settings.sessionAutoSave);
		else if (key == "session_autosave_interval_ms") Parse(value, settings.sessionAutoSaveIntervalMs);
		else if (key == "gamepad_mouse_sensitivity") Parse(value, settings.gamepadMouseSensitivity);
	}
	settings.Normalize();
	return true;
}

bool Save(const Settings &settings, const std::filesystem::path &path)
{
	std::ofstream file(path, std::ios::trunc);
	if (!file) return false;

	file << "# Prefix Explorer の設定ファイル\n"
			"# '#' 以降はコメント。不正な値は安全な範囲に丸められます。\n\n"
			"[font]\n"
		 << "font_file=" << settings.fontFile << '\n'
		 << "font_size=" << settings.fontSize
		 << "\n\n"
			"[window]\n"
		 << "window_width=" << settings.windowWidth << '\n'
		 << "window_height=" << settings.windowHeight << '\n'
		 << "bottom_panel_y=" << settings.bottomPanelY << '\n'
		 << "min_panel_height=" << settings.minPanelHeight
		 << "\n\n"
			"[text_layout]\n"
		 << "line_gap=" << settings.lineGap << '\n'
		 << "min_line_height=" << settings.minLineHeight << '\n'
		 << "fallback_line_height=" << settings.fallbackLineHeight << '\n'
		 << "padding=" << settings.padding << '\n'
		 << "tab_bar_padding=" << settings.tabBarPadding << '\n'
		 << "tab_bar_min_height=" << settings.tabBarMinHeight << '\n'
		 << "status_padding=" << settings.statusPadding << '\n'
		 << "status_min_height=" << settings.statusMinHeight << '\n'
		 << "status_fallback_height=" << settings.statusFallbackHeight << '\n'
		 << "menu_item_padding=" << settings.menuItemPadding << '\n'
		 << "menu_min_item_height=" << settings.menuMinItemHeight << '\n'
		 << "menu_fallback_item_height=" << settings.menuFallbackItemHeight
		 << "\n\n"
			"[filer]\n"
		 << "filer_header_extra=" << settings.filerHeaderExtra << '\n'
		 << "filer_name_inset=" << settings.filerNameInset << '\n'
		 << "filer_right_inset=" << settings.filerRightInset << '\n'
		 << "filer_size_column_width=" << settings.filerSizeColumnWidth << '\n'
		 << "filer_date_column_width=" << settings.filerDateColumnWidth << '\n'
		 << "filer_type_column_width=" << settings.filerTypeColumnWidth << '\n'
		 << "filer_details_min_width=" << settings.filerDetailsMinWidth << '\n'
		 << "filer_header_text_inset_y=" << settings.filerHeaderTextInsetY << '\n'
		 << "filer_row_text_inset_y=" << settings.filerRowTextInsetY
		 << "\n\n"
			"[limits]\n"
		 << "text_cache_entries=" << settings.textCacheMaxEntries << '\n'
		 << "text_cache_bytes=" << settings.textCacheMaxBytes << '\n'
		 << "undo_limit=" << settings.undoLimit << '\n'
		 << "undo_byte_limit=" << settings.undoByteLimit << '\n'
		 << "tab_width=" << settings.tabWidth << '\n'
		 << "output_line_limit=" << settings.outputLineLimit << '\n'
		 << "editor_max_file_bytes=" << settings.editorMaxFileBytes
		 << "\n\n"
			"[encoding]\n"
		 << "text_encoding=" << TextEncodingName(settings.textEncoding)
		 << "\n\n"
			"[session]\n"
		 << "session_file=" << settings.sessionFile << '\n'
		 << "session_autosave=" << (settings.sessionAutoSave ? "true" : "false") << '\n'
		 << "session_autosave_interval_ms=" << settings.sessionAutoSaveIntervalMs
		 << "\n\n"
			"[gamepad]\n"
		 << "gamepad_mouse_sensitivity=" << settings.gamepadMouseSensitivity << '\n';
	file.flush();
	return file.good();
}

Settings &Mutable()
{
	static Settings value{};
	return value;
}

const Settings &Current() { return Mutable(); }

void Apply(Settings value) { Mutable() = std::move(value); }

int LineHeight(SDL3::TTF::Font *font, int extra, int minHeight, int fallback)
{
	const int line = font && *font ? font->GetLineSkip() + extra : fallback;
	return std::max(minHeight, line);
}
} // namespace config
