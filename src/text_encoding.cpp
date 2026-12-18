#include "text_encoding.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <limits>

#include "platform.h"

namespace
{
constexpr std::string_view utf8BomBytes = "\xEF\xBB\xBF";

std::string Lower(std::string_view text)
{
	std::string result(text);
	std::transform(result.begin(), result.end(), result.begin(),
				   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return result;
}

bool ParseCodePageNumber(std::string_view text, unsigned int &codePage)
{
	if (text.empty()) return false;
	std::size_t index = 0;
	if (text[index] == '+') ++index;
	if (index >= text.size()) return false;
	unsigned long value = 0;
	for (; index < text.size(); ++index)
	{
		const unsigned char c = static_cast<unsigned char>(text[index]);
		if (c < '0' || c > '9') return false;
		const auto digit = static_cast<unsigned long>(c - '0');
		const auto maxValue = static_cast<unsigned long>((std::numeric_limits<unsigned int>::max)());
		if (value > (maxValue - digit) / 10) return false;
		value = value * 10 + digit;
	}
	if (value == 0) return false;
	codePage = static_cast<unsigned int>(value);
	return true;
}
} // namespace

bool ParseTextEncoding(std::string_view text, TextEncoding &encoding)
{
	const auto lower = Lower(text);
	if (lower == "utf8" || lower == "utf-8")
	{
		encoding = TextEncoding::Utf8();
		return true;
	}
	// 少数の別名だけ受け付ける。未知のコードページは数字 / cpNNN で指定する。
	if (lower == "cp932" || lower == "shift_jis" || lower == "shift-jis" || lower == "sjis")
	{
		encoding = {932};
		return true;
	}

	std::string_view number = lower;
	if (number.rfind("cp", 0) == 0) number.remove_prefix(2);
	unsigned int codePage = 0;
	if (!ParseCodePageNumber(number, codePage)) return false;
	encoding = {codePage};
	return true;
}

std::string TextEncodingName(TextEncoding encoding)
{
	if (encoding.IsUtf8()) return "utf8";
	return "cp" + std::to_string(encoding.codePage);
}

std::string TextEncodingDisplayName(TextEncoding encoding)
{
	if (encoding.IsUtf8()) return "UTF-8";
	if (encoding.codePage == 932) return "CP932";
	return "CP" + std::to_string(encoding.codePage);
}

unsigned int TextEncodingCodePage(TextEncoding encoding) { return encoding.codePage; }

namespace text_encoding
{
DecodeResult DecodeText(std::string_view bytes, TextEncoding encoding)
{
	DecodeResult result;
	result.encoding = encoding;

	std::string_view body = bytes;
	if (encoding.IsUtf8() && body.substr(0, utf8BomBytes.size()) == utf8BomBytes)
	{
		body.remove_prefix(utf8BomBytes.size());
		result.utf8Bom = true;
	}

	auto converted = platform::DecodeCodePage(body, TextEncodingCodePage(encoding), true);
	if (!converted.ok)
	{
		if (!converted.supported)
			result.error = "この実行環境では文字コード " + TextEncodingDisplayName(encoding) +
						   " を扱えません。UTF-8 か別のコードページを指定してください。";
		else if (encoding.IsUtf8())
			result.error =
				"UTF-8 として読み込めません。別のコードページの場合は --encoding <cp番号> を指定してください。";
		else
			result.error =
				TextEncodingDisplayName(encoding) + " として読み込めません。文字コードが異なる可能性があります。";
		return result;
	}

	result.utf8 = std::move(converted.text);
	result.ok = true;
	return result;
}

EncodeResult EncodeText(std::string_view utf8, TextEncoding encoding, bool utf8Bom, bool replaceUnencodable)
{
	EncodeResult result;
	auto converted = platform::EncodeCodePage(utf8, TextEncodingCodePage(encoding), replaceUnencodable);
	result.lossy = converted.lossy;
	if (!converted.ok)
	{
		if (!converted.supported)
		{
			result.error = "この実行環境では文字コード " + TextEncodingDisplayName(encoding) +
						   " を扱えません。UTF-8 か別のコードページを指定してください。";
			return result;
		}
		// Windows では未対応文字を usedDefault として検出できるが、POSIX の
		// iconv は厳密変換の失敗理由を区別しない。未対応文字なら置換可能かを
		// 確認して、警告ダイアログから「? に置き換えて保存」へ進める。
		if (!result.lossy && !replaceUnencodable && !encoding.IsUtf8())
		{
			auto probe = platform::EncodeCodePage(utf8, TextEncodingCodePage(encoding), true);
			result.lossy = probe.ok && probe.lossy;
		}
		result.error =
			result.lossy ? "指定の文字コードで保存できない文字があります" : "指定の文字コードへ変換できません";
		return result;
	}

	result.bytes = std::move(converted.text);
	if (encoding.IsUtf8() && utf8Bom) result.bytes.insert(0, utf8BomBytes);
	result.ok = true;
	return result;
}

ConsoleDecode DecodeConsole(std::string_view bytes, TextEncoding encoding, bool partial)
{
	ConsoleDecode result;
	if (bytes.empty()) return result;

	const unsigned int codePage = TextEncodingCodePage(encoding);
	auto exact = platform::DecodeCodePage(bytes, codePage, true);
	if (exact.ok)
	{
		result.text = std::move(exact.text);
		result.consumed = bytes.size();
		return result;
	}

	if (partial)
	{
		// マルチバイト文字の途中で切れている可能性がある。末尾を数バイト
		// 削って読めた分だけを表示し、続きは次フレームに回す。
		const std::size_t limit = encoding.IsUtf8() ? 3 : 1;
		for (std::size_t trim = 1; trim <= limit && trim <= bytes.size(); ++trim)
		{
			// 全バイトを切り詰めると空バッファになる。空のデコードは成功するため、
			// バッファ全体が未完成のマルチバイト列なら consumed = 0 で全バイトを持ち越す。
			const auto head = bytes.substr(0, bytes.size() - trim);
			auto shorter = platform::DecodeCodePage(head, codePage, true);
			if (shorter.ok)
			{
				result.text = std::move(shorter.text);
				result.consumed = head.size();
				return result;
			}
		}
	}

	auto lenient = platform::DecodeCodePage(bytes, codePage, false);
	result.text = lenient.ok ? std::move(lenient.text) : std::string{};
	result.consumed = bytes.size();
	return result;
}

std::string EncodeConsole(std::string_view utf8, TextEncoding encoding)
{
	auto converted = platform::EncodeCodePage(utf8, TextEncodingCodePage(encoding), true);
	return converted.ok ? std::move(converted.text) : std::string(utf8);
}
} // namespace text_encoding
