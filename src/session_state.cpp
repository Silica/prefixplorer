#include "session_state.h"

#include <charconv>
#include <fstream>
#include <limits>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>

#include "path_util.h"

namespace
{
constexpr std::string_view headerV1 = "PREFIX_EXPLORER_SESSION 1";
constexpr std::string_view headerV2 = "PREFIX_EXPLORER_SESSION 2";
constexpr std::size_t maxTabsPerPanel = 4096;
constexpr std::size_t maxEncodedPathLength = 131072;

char KindCode(session::TabKind kind)
{
	switch (kind)
	{
	case session::TabKind::Filer: return 'F';
	case session::TabKind::Editor: return 'E';
	case session::TabKind::ImagePreview: return 'I';
	case session::TabKind::CommandPrompt: return 'C';
	}
	return '?';
}

bool ParseKind(char code, session::TabKind &kind)
{
	switch (code)
	{
	case 'F': kind = session::TabKind::Filer; return true;
	case 'E': kind = session::TabKind::Editor; return true;
	case 'I': kind = session::TabKind::ImagePreview; return true;
	case 'C': kind = session::TabKind::CommandPrompt; return true;
	default: return false;
	}
}

std::string EncodeHex(std::string_view text)
{
	if (text.empty()) return "-";
	static constexpr char digits[] = "0123456789abcdef";
	std::string encoded;
	encoded.reserve(text.size() * 2);
	for (auto c : text)
	{
		const unsigned char byte = static_cast<unsigned char>(c);
		encoded += digits[byte >> 4];
		encoded += digits[byte & 0x0f];
	}
	return encoded;
}

int HexValue(char c)
{
	if (c >= '0' && c <= '9') return c - '0';
	if (c >= 'a' && c <= 'f') return c - 'a' + 10;
	if (c >= 'A' && c <= 'F') return c - 'A' + 10;
	return -1;
}

bool DecodeHex(std::string_view encoded, std::string &decoded)
{
	if (encoded == "-")
	{
		decoded.clear();
		return true;
	}
	if (encoded.size() % 2 != 0 || encoded.size() > maxEncodedPathLength) return false;
	decoded.clear();
	decoded.reserve(encoded.size() / 2);
	for (std::size_t i = 0; i < encoded.size(); i += 2)
	{
		const int high = HexValue(encoded[i]);
		const int low = HexValue(encoded[i + 1]);
		if (high < 0 || low < 0) return false;
		decoded += static_cast<char>((high << 4) | low);
	}
	return true;
}

bool ParseSize(std::string_view text, std::size_t &value)
{
	uint64_t parsed = 0;
	const auto result = std::from_chars(text.data(), text.data() + text.size(), parsed);
	if (text.empty() || result.ec != std::errc{} || result.ptr != text.data() + text.size() ||
		parsed > std::numeric_limits<std::size_t>::max())
		return false;
	value = static_cast<std::size_t>(parsed);
	return true;
}

bool HasExtraToken(std::istringstream &line)
{
	std::string extra;
	return static_cast<bool>(line >> extra);
}
} // namespace

bool session::Save(const State &state, const std::filesystem::path &path, std::string &error)
{
	error.clear();
	for (const auto &panel : state)
	{
		if (panel.tabs.empty() || panel.tabs.size() > maxTabsPerPanel || panel.activeTab >= panel.tabs.size())
		{
			error = "保存するセッションのタブ情報が不正です";
			return false;
		}
		for (const auto &tab : panel.tabs)
		{
			if (KindCode(tab.kind) == '?')
			{
				error = "保存するセッションに未知のタブ種類があります";
				return false;
			}
		}
	}

	const auto parent = path.parent_path();
	if (!parent.empty())
	{
		std::error_code ec;
		std::filesystem::create_directories(parent, ec);
		if (ec)
		{
			error = "セッション保存先のディレクトリを作成できません: " + ToUtf8(parent) + " (" + ec.message() + ")";
			return false;
		}
	}

	std::ofstream output(path, std::ios::binary | std::ios::trunc);
	if (!output)
	{
		error = "セッションファイルを作成できません: " + ToUtf8(path);
		return false;
	}

	output << headerV2 << '\n';
	for (std::size_t panelIndex = 0; panelIndex < state.size(); ++panelIndex)
	{
		const auto &panel = state[panelIndex];
		output << "P " << panelIndex << ' ' << panel.activeTab << ' ' << panel.tabs.size() << '\n';
		for (const auto &tab : panel.tabs)
		{
			const char code = KindCode(tab.kind);
			output << "T " << code << ' ' << EncodeHex(ToUtf8(tab.path)) << ' ' << TextEncodingName(tab.encoding)
				   << '\n';
		}
	}
	output.flush();
	if (!output)
	{
		error = "セッションファイルを書き込めません: " + ToUtf8(path);
		return false;
	}
	return true;
}

bool session::Load(State &state, const std::filesystem::path &path, std::string &error)
{
	error.clear();
	std::ifstream input(path, std::ios::binary);
	if (!input)
	{
		error = "セッションファイルを読み込めません: " + ToUtf8(path);
		return false;
	}

	std::string lineText;
	if (!std::getline(input, lineText))
	{
		error = "セッションファイルの形式が不正です: " + ToUtf8(path);
		return false;
	}
	const bool version2 = lineText == headerV2;
	if (!version2 && lineText != headerV1)
	{
		error = "セッションファイルの形式が不正です: " + ToUtf8(path);
		return false;
	}

	State loaded;
	for (std::size_t expectedIndex = 0; expectedIndex < loaded.size(); ++expectedIndex)
	{
		if (!std::getline(input, lineText))
		{
			error = "セッションファイルにパネル情報がありません: " + ToUtf8(path);
			return false;
		}
		std::istringstream panelLine(lineText);
		std::string marker;
		std::string panelIndexText;
		std::string activeText;
		std::string countText;
		if (!(panelLine >> marker >> panelIndexText >> activeText >> countText) || HasExtraToken(panelLine))
		{
			error = "セッションファイルのパネル情報が不正です: " + ToUtf8(path);
			return false;
		}
		std::size_t panelIndex = 0;
		std::size_t activeTab = 0;
		std::size_t tabCount = 0;
		if (marker != "P" || !ParseSize(panelIndexText, panelIndex) || panelIndex != expectedIndex ||
			!ParseSize(activeText, activeTab) || !ParseSize(countText, tabCount) || tabCount == 0 ||
			tabCount > maxTabsPerPanel || activeTab >= tabCount)
		{
			error = "セッションファイルのパネル情報が不正です: " + ToUtf8(path);
			return false;
		}

		auto &panel = loaded[expectedIndex];
		panel.activeTab = activeTab;
		panel.tabs.reserve(tabCount);
		for (std::size_t tabIndex = 0; tabIndex < tabCount; ++tabIndex)
		{
			if (!std::getline(input, lineText))
			{
				error = "セッションファイルにタブ情報がありません: " + ToUtf8(path);
				return false;
			}
			std::istringstream tabLine(lineText);
			std::string kindText;
			std::string pathHex;
			std::string encodingText;
			if (!(tabLine >> marker >> kindText >> pathHex) || marker != "T" || kindText.size() != 1)
			{
				error = "セッションファイルのタブ情報が不正です: " + ToUtf8(path);
				return false;
			}
			TextEncoding encoding = TextEncoding::Utf8();
			if (version2)
			{
				if (!(tabLine >> encodingText) || HasExtraToken(tabLine) || !ParseTextEncoding(encodingText, encoding))
				{
					error = "セッションファイルのタブ情報が不正です: " + ToUtf8(path);
					return false;
				}
			}
			else if (HasExtraToken(tabLine))
			{
				error = "セッションファイルのタブ情報が不正です: " + ToUtf8(path);
				return false;
			}
			TabKind kind{};
			std::string pathText;
			if (!ParseKind(kindText.front(), kind) || !DecodeHex(pathHex, pathText))
			{
				error = "セッションファイルのタブ情報が不正です: " + ToUtf8(path);
				return false;
			}
			panel.tabs.push_back({kind, PathFromUtf8(pathText), encoding});
		}
	}
	if (std::getline(input, lineText))
	{
		error = "セッションファイルに余分なデータがあります: " + ToUtf8(path);
		return false;
	}
	if (input.bad())
	{
		error = "セッションファイルを最後まで読み込めません: " + ToUtf8(path);
		return false;
	}

	state = std::move(loaded);
	return true;
}
