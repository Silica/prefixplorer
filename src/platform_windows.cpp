#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include "platform.h"

#include <chrono>
#include <cstdint>
#include <string>
#include <system_error>
#include <vector>

#include <windows.h>

#include "utf8.h"

namespace platform
{
namespace
{
// cmd.exe は独自の引用符規則でコマンド行を解釈する。SDL の引数結合は
// " を \" にエスケープするため、引数としてではなくコマンド行として渡す。
std::string WindowsCommandLine(std::string_view command)
{
	std::string commandLine = "cmd /C ";
	if (!command.empty() && command.front() == '"')
	{
		// 先頭が " のコマンド行は cmd /C が先頭と末尾の " を取り除いてしまう。
		// 全体をもう一重 " で囲み、元のコマンド行がそのまま残るようにする。
		commandLine += '"';
		commandLine += command;
		commandLine += '"';
	}
	else
	{
		commandLine += command;
	}
	return commandLine;
}

std::filesystem::file_time_type FileTimeFromWindowsTicks(std::uint64_t ticks)
{
	// FILETIME は 1601-01-01 からの 100ns 単位。Unix エポックへ変換する。
	constexpr std::int64_t epochDifference = 116444736000000000LL;
	const auto unixTicks = static_cast<std::int64_t>(ticks) - epochDifference;
	const auto duration = std::chrono::duration_cast<std::chrono::system_clock::duration>(
		std::chrono::duration<std::int64_t, std::ratio<1, 10000000>>(unixTicks));
	const auto systemTime = std::chrono::system_clock::time_point(duration);
	return std::chrono::clock_cast<std::chrono::file_clock>(systemTime);
}
} // namespace

ShellCommand MakeShellCommand(std::string_view command)
{
	ShellCommand result;
	result.arguments = {"cmd", "/C", std::string(command)};
	result.command_line = WindowsCommandLine(command);
	return result;
}

const char *LineEnding() { return "\r\n"; }

unsigned int SystemAnsiCodePage() { return static_cast<unsigned int>(::GetACP()); }

unsigned int ConsoleCodePage()
{
	const UINT codePage = ::GetConsoleOutputCP();
	if (codePage != 0) return static_cast<unsigned int>(codePage);
	return SystemAnsiCodePage();
}

TextEncoding DefaultTextEncoding() { return TextEncoding{932}; }

TextConversion DecodeCodePage(std::string_view bytes, unsigned int codePage, bool strict)
{
	TextConversion result;
	if (bytes.empty())
	{
		result.ok = true;
		return result;
	}
	if (!::IsValidCodePage(static_cast<UINT>(codePage)))
	{
		result.supported = false;
		return result;
	}

	const DWORD flags = strict ? MB_ERR_INVALID_CHARS : 0;
	const int length = ::MultiByteToWideChar(static_cast<UINT>(codePage), flags, bytes.data(),
											 static_cast<int>(bytes.size()), nullptr, 0);
	if (length <= 0) return result;

	std::wstring wide(static_cast<std::size_t>(length), L'\0');
	if (::MultiByteToWideChar(static_cast<UINT>(codePage), flags, bytes.data(), static_cast<int>(bytes.size()),
							  wide.data(), length) <= 0)
		return result;

	const int utf8Length = ::WideCharToMultiByte(CP_UTF8, 0, wide.data(), length, nullptr, 0, nullptr, nullptr);
	if (utf8Length < 0) return result;
	result.text.resize(static_cast<std::size_t>(utf8Length));
	if (utf8Length > 0 &&
		::WideCharToMultiByte(CP_UTF8, 0, wide.data(), length, result.text.data(), utf8Length, nullptr, nullptr) <= 0)
	{
		result.text.clear();
		return result;
	}
	result.ok = true;
	return result;
}

TextConversion EncodeCodePage(std::string_view utf8, unsigned int codePage, bool replaceUnencodable)
{
	TextConversion result;
	if (utf8.empty())
	{
		result.ok = true;
		return result;
	}
	if (!::IsValidCodePage(static_cast<UINT>(codePage)))
	{
		result.supported = false;
		return result;
	}

	const int wideLength =
		::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
	if (wideLength <= 0) return result;
	std::wstring wide(static_cast<std::size_t>(wideLength), L'\0');
	if (::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), wide.data(),
							  wideLength) <= 0)
		return result;

	if (codePage == CP_UTF8)
	{
		result.text.assign(utf8);
		result.ok = true;
		return result;
	}

	if (!replaceUnencodable)
	{
		BOOL usedDefault = FALSE;
		const int length = ::WideCharToMultiByte(static_cast<UINT>(codePage), WC_NO_BEST_FIT_CHARS, wide.data(),
												 wideLength, nullptr, 0, nullptr, &usedDefault);
		if (length < 0) return result;
		std::string encoded(static_cast<std::size_t>(length), '\0');
		if (length > 0 && ::WideCharToMultiByte(static_cast<UINT>(codePage), WC_NO_BEST_FIT_CHARS, wide.data(),
												wideLength, encoded.data(), length, nullptr, &usedDefault) <= 0)
			return result;
		result.text = std::move(encoded);
		result.lossy = usedDefault != FALSE;
		result.ok = !result.lossy;
		return result;
	}

	char buffer[8];
	for (std::size_t i = 0; i < wide.size();)
	{
		std::size_t step = 1;
		const wchar_t value = wide[i];
		if (value >= 0xD800 && value <= 0xDBFF && i + 1 < wide.size() && wide[i + 1] >= 0xDC00 && wide[i + 1] <= 0xDFFF)
			step = 2;

		BOOL usedDefault = FALSE;
		const int length =
			::WideCharToMultiByte(static_cast<UINT>(codePage), WC_NO_BEST_FIT_CHARS, &wide[i], static_cast<int>(step),
								  buffer, static_cast<int>(sizeof(buffer)), nullptr, &usedDefault);
		if (length <= 0 || usedDefault)
		{
			result.text += '?';
			result.lossy = true;
		}
		else result.text.append(buffer, static_cast<std::size_t>(length));
		i += step;
	}
	result.ok = true;
	return result;
}

bool LocalTime(std::time_t time, std::tm &out) { return localtime_s(&out, &time) == 0; }

bool InspectPath(const std::filesystem::path &path, FileAttributes &attributes)
{
	attributes = {};
	WIN32_FILE_ATTRIBUTE_DATA data{};
	if (!::GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data)) return false;

	const DWORD fileAttributes = data.dwFileAttributes;
	if ((fileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0)
	{
		std::error_code ec;
		const auto linkStatus = std::filesystem::symlink_status(path, ec);
		if (!ec && std::filesystem::is_symlink(linkStatus))
		{
			attributes.isSymlink = true;
			const auto targetStatus = std::filesystem::status(path, ec);
			if (!ec)
			{
				attributes.isDirectory = std::filesystem::is_directory(targetStatus);
				attributes.isRegularFile = std::filesystem::is_regular_file(targetStatus);
			}
			if (!attributes.isDirectory)
			{
				ec.clear();
				const auto size = std::filesystem::file_size(path, ec);
				if (!ec)
				{
					attributes.hasSize = true;
					attributes.size = size;
				}
			}
			ec.clear();
			const auto modified = std::filesystem::last_write_time(path, ec);
			if (!ec)
			{
				attributes.hasModifiedTime = true;
				attributes.modifiedTime = modified;
			}
			return true;
		}
	}

	attributes.isDirectory = (fileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
	attributes.isRegularFile =
		!attributes.isDirectory && (fileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)) == 0;
	if (attributes.isRegularFile)
	{
		attributes.hasSize = true;
		attributes.size = (static_cast<std::uintmax_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
	}
	attributes.hasModifiedTime = true;
	const std::uint64_t ticks =
		(static_cast<std::uint64_t>(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
	attributes.modifiedTime = FileTimeFromWindowsTicks(ticks);
	return true;
}

RenameResult RenameNoReplace(const std::filesystem::path &from, const std::filesystem::path &to)
{
	// MOVEFILE_REPLACE_EXISTING を付けないことで、宛先がある場合は失敗する。
	if (::MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_WRITE_THROUGH)) return {RenameStatus::Ok, {}};

	const DWORD code = ::GetLastError();
	RenameResult result;
	result.error = std::error_code(static_cast<int>(code), std::system_category()).message();
	switch (code)
	{
	case ERROR_ALREADY_EXISTS:
	case ERROR_FILE_EXISTS:
	case ERROR_DIR_NOT_EMPTY: result.status = RenameStatus::DestinationExists; break;
	case ERROR_NOT_SAME_DEVICE: result.status = RenameStatus::CrossDevice; break;
	default: result.status = RenameStatus::Failed; break;
	}
	return result;
}
} // namespace platform
