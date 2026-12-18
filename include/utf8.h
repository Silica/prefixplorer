#pragma once

#include <cstddef>
#include <cstdlib>
#include <limits>
#include <string>
#include <string_view>

namespace utf8
{
inline bool IsContinuation(unsigned char c) { return (c & 0xC0) == 0x80; }

// 文字列全体が妥当な UTF-8 かどうか。BOM は文字として扱う。
inline bool IsValid(std::string_view text)
{
	for (std::size_t i = 0; i < text.size();)
	{
		const auto lead = static_cast<unsigned char>(text[i]);
		if (lead < 0x80)
		{
			++i;
			continue;
		}

		std::size_t length = 0;
		unsigned int codepoint = 0;
		if ((lead & 0xE0) == 0xC0)
		{
			length = 2;
			codepoint = lead & 0x1Fu;
		}
		else if ((lead & 0xF0) == 0xE0)
		{
			length = 3;
			codepoint = lead & 0x0Fu;
		}
		else if ((lead & 0xF8) == 0xF0)
		{
			length = 4;
			codepoint = lead & 0x07u;
		}
		else return false;

		if (i + length > text.size()) return false;
		for (std::size_t offset = 1; offset < length; ++offset)
		{
			const auto continuation = static_cast<unsigned char>(text[i + offset]);
			if (!IsContinuation(continuation)) return false;
			codepoint = (codepoint << 6) | (continuation & 0x3Fu);
		}

		// 過長表現・サロゲート・範囲外を拒否する。
		if ((length == 2 && codepoint < 0x80) || (length == 3 && codepoint < 0x800) ||
			(length == 4 && codepoint < 0x10000) || (codepoint >= 0xD800 && codepoint <= 0xDFFF) ||
			codepoint > 0x10FFFF)
			return false;
		i += length;
	}
	return true;
}

inline std::size_t PrevBoundary(std::string_view text, std::size_t pos)
{
	if (pos == 0) return 0;
	--pos;
	while (pos > 0 && IsContinuation(static_cast<unsigned char>(text[pos]))) --pos;
	return pos;
}

inline std::size_t NextBoundary(std::string_view text, std::size_t pos)
{
	if (pos >= text.size()) return text.size();
	++pos;
	while (pos < text.size() && IsContinuation(static_cast<unsigned char>(text[pos]))) ++pos;
	return pos;
}

inline std::size_t CharacterCount(std::string_view text)
{
	std::size_t count = 0;
	for (char c : text)
		if (!IsContinuation(static_cast<unsigned char>(c))) ++count;
	return count;
}

// text を maxWidth ピクセル以内に収め、はみ出す場合は ellipsis を付ける。
// widthOf は1文字の文字列または text 全体の描画幅を返す。
template <class WidthOf>
std::string Ellipsize(std::string_view text, int maxWidth, WidthOf widthOf, std::string_view ellipsis = "…")
{
	if (maxWidth <= 0) return {};
	if (widthOf(text) <= maxWidth) return std::string(text);

	if (widthOf(ellipsis) > maxWidth) return {};
	const int available = maxWidth - widthOf(ellipsis);
	std::size_t end = 0;
	int width = 0;
	for (std::size_t pos = 0; pos < text.size();)
	{
		const std::size_t next = NextBoundary(text, pos);
		const int charWidth = widthOf(text.substr(pos, next - pos));
		if (width + charWidth > available) break;
		width += charWidth;
		end = next;
		pos = next;
	}
	return std::string(text.substr(0, end)) + std::string(ellipsis);
}

// begin を左端として描画したとき、target に最も近い文字境界を返す。
// widthOf には境界1つ分の文字列が渡される。
template <class WidthOf>
std::size_t NearestBoundaryByWidth(std::string_view text, std::size_t begin, int target, WidthOf widthOf)
{
	if (begin > text.size()) return text.size();
	std::size_t best = begin;
	int bestDistance = std::numeric_limits<int>::max();
	int width = 0;
	for (std::size_t pos = begin;;)
	{
		const int distance = std::abs(width - target);
		if (distance < bestDistance)
		{
			bestDistance = distance;
			best = pos;
		}
		if (pos >= text.size()) break;
		const auto next = NextBoundary(text, pos);
		width += widthOf(text.substr(pos, next - pos));
		pos = next;
	}
	return best;
}
} // namespace utf8
