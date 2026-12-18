#pragma once

#include <array>
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

#include "text_encoding.h"

namespace session
{
enum class TabKind
{
	Filer,
	Editor,
	ImagePreview,
	CommandPrompt,
};

struct TabState
{
	TabKind kind = TabKind::Filer;
	std::filesystem::path path;
	// エディタタブの読み書きに使う文字コード。それ以外は Utf8 のまま。
	TextEncoding encoding = TextEncoding::Utf8();
	bool operator==(const TabState &) const = default;
};

struct PanelState
{
	std::size_t activeTab = 0;
	std::vector<TabState> tabs;
	bool operator==(const PanelState &) const = default;
};

using State = std::array<PanelState, 3>;

bool Save(const State &state, const std::filesystem::path &path, std::string &error);
bool Load(State &state, const std::filesystem::path &path, std::string &error);
} // namespace session
