#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include "platform.h"

#include <cerrno>
#include <chrono>
#include <string>
#include <sys/stat.h>
#include <system_error>

#include <iconv.h>

#include "utf8.h"

#if defined(__linux__)
#include <fcntl.h>
#include <stdio.h>
#elif defined(__APPLE__)
#include <stdio.h>
#endif

namespace platform
{
namespace
{
constexpr unsigned int utf8CodePage = 65001;

const char *IconvName(unsigned int codePage)
{
	// iconv は名前指定のみ受け付ける。対応する名前は実装依存なので、
	// よく使うコードページだけ明示的に対応付ける。
	switch (codePage)
	{
	case 932: return "CP932";
	case 936: return "CP936";
	case 949: return "CP949";
	case 950: return "CP950";
	case 1250: return "CP1250";
	case 1251: return "CP1251";
	case 1252: return "CP1252";
	case 1253: return "CP1253";
	case 1254: return "CP1254";
	case 1255: return "CP1255";
	case 1256: return "CP1256";
	case 1257: return "CP1257";
	case 1258: return "CP1258";
	case 874: return "CP874";
	case 51932: return "EUC-JP";
	case 20932: return "EUC-JP";
	case 50220: return "ISO-2022-JP";
	case 50222: return "ISO-2022-JP";
	default: return nullptr;
	}
}

std::string ReplaceInvalidUtf8(std::string_view bytes)
{
	std::string result;
	result.reserve(bytes.size());
	for (std::size_t i = 0; i < bytes.size();)
	{
		const std::size_t next = utf8::NextBoundary(bytes, i);
		if (utf8::IsValid(bytes.substr(i, next - i))) result.append(bytes.substr(i, next - i));
		else result += '?';
		i = next;
	}
	return result;
}

TextConversion UnsupportedCodePage()
{
	TextConversion result;
	result.supported = false;
	return result;
}

TextConversion Convert(const char *to, const char *from, std::string_view input, bool strict)
{
	TextConversion result;
	iconv_t converter = ::iconv_open(to, from);
	if (converter == reinterpret_cast<iconv_t>(-1))
	{
		// 名前の未対応と、それ以外の失敗を区別する。
		result.supported = (errno != EINVAL);
		return result;
	}

	std::string output;
	char buffer[4096];
	std::size_t remaining = input.size();
	char *current = const_cast<char *>(input.data());
	bool lossy = false;
	while (remaining > 0)
	{
		char *out = buffer;
		std::size_t available = sizeof(buffer);
		const std::size_t status = ::iconv(converter, &current, &remaining, &out, &available);
		output.append(buffer, sizeof(buffer) - available);
		if (status != static_cast<std::size_t>(-1)) continue;
		if (errno == E2BIG) continue;
		if (!strict && (errno == EILSEQ || errno == EINVAL))
		{
			// 不正なバイトを1つ読み飛ばし、文字列全体は失わない。
			output += '?';
			lossy = true;
			++current;
			--remaining;
			::iconv(converter, nullptr, nullptr, nullptr, nullptr);
			continue;
		}
		::iconv_close(converter);
		return result;
	}
	::iconv_close(converter);
	result.text = std::move(output);
	result.ok = true;
	result.lossy = lossy;
	return result;
}

#if defined(__linux__) || defined(__APPLE__)
RenameResult RenameError(int code)
{
	RenameResult result;
	result.error = std::error_code(code, std::generic_category()).message();
	if (code == EEXIST || code == ENOTEMPTY) result.status = RenameStatus::DestinationExists;
	else if (code == EXDEV) result.status = RenameStatus::CrossDevice;
	else result.status = RenameStatus::Failed;
	return result;
}
#endif

std::filesystem::file_time_type FileTimeFromTimespec(const struct timespec &ts)
{
	using namespace std::chrono;
	const auto duration = seconds(ts.tv_sec) + nanoseconds(ts.tv_nsec);
	const auto systemTime = system_clock::time_point(duration_cast<system_clock::duration>(duration));
	return []<typename SystemTime>(const SystemTime &t) {
		if constexpr (requires { clock_cast<file_clock>(t); }) return clock_cast<file_clock>(t);
		else return file_clock::from_sys(t);
	}(systemTime);
}

void FillFileAttributes(const struct stat &st, FileAttributes &attributes)
{
	attributes.isDirectory = S_ISDIR(st.st_mode);
	attributes.isRegularFile = S_ISREG(st.st_mode);
	if (attributes.isRegularFile)
	{
		attributes.hasSize = true;
		attributes.size = static_cast<std::uintmax_t>(st.st_size);
	}
#if defined(__APPLE__)
	const auto &modified = st.st_mtimespec;
#else
	const auto &modified = st.st_mtim;
#endif
	attributes.hasModifiedTime = true;
	attributes.modifiedTime = FileTimeFromTimespec(modified);
}
} // namespace

bool InspectPath(const std::filesystem::path &path, FileAttributes &attributes)
{
	attributes = {};
	struct stat linkStatus{};
	if (::lstat(path.c_str(), &linkStatus) != 0) return false;

	attributes.isSymlink = S_ISLNK(linkStatus.st_mode);
	if (!attributes.isSymlink)
	{
		FillFileAttributes(linkStatus, attributes);
		return true;
	}

	struct stat targetStatus{};
	if (::stat(path.c_str(), &targetStatus) == 0) FillFileAttributes(targetStatus, attributes);
	return true;
}

ShellCommand MakeShellCommand(std::string_view command)
{
	ShellCommand result;
	result.arguments = {"/bin/sh", "-c", std::string(command)};
	return result;
}

const char *LineEnding() { return "\n"; }

unsigned int SystemAnsiCodePage() { return utf8CodePage; }

unsigned int ConsoleCodePage() { return utf8CodePage; }

TextEncoding DefaultTextEncoding() { return TextEncoding::Utf8(); }

TextConversion DecodeCodePage(std::string_view bytes, unsigned int codePage, bool strict)
{
	if (codePage == utf8CodePage)
	{
		TextConversion result;
		if (utf8::IsValid(bytes))
		{
			result.text.assign(bytes);
			result.ok = true;
			return result;
		}
		if (strict) return result;
		result.text = ReplaceInvalidUtf8(bytes);
		result.ok = true;
		result.lossy = true;
		return result;
	}
	const char *name = IconvName(codePage);
	if (!name) return UnsupportedCodePage();
	return Convert("UTF-8", name, bytes, strict);
}

TextConversion EncodeCodePage(std::string_view utf8, unsigned int codePage, bool replaceUnencodable)
{
	TextConversion result;
	if (codePage == utf8CodePage)
	{
		if (!utf8::IsValid(utf8)) return result;
		result.text.assign(utf8);
		result.ok = true;
		return result;
	}

	const char *name = IconvName(codePage);
	if (!name) return UnsupportedCodePage();
	if (!replaceUnencodable) return Convert(name, "UTF-8", utf8, true);
	if (!utf8::IsValid(utf8)) return result;

	iconv_t converter = ::iconv_open(name, "UTF-8");
	if (converter == reinterpret_cast<iconv_t>(-1))
	{
		result.supported = (errno != EINVAL);
		return result;
	}

	bool lossy = false;
	std::string output;
	for (std::size_t i = 0; i < utf8.size();)
	{
		const std::size_t next = utf8::NextBoundary(utf8, i);
		const std::string_view character = utf8.substr(i, next - i);
		char buffer[16];
		char *in = const_cast<char *>(character.data());
		std::size_t remaining = character.size();
		char *out = buffer;
		std::size_t available = sizeof(buffer);
		const std::size_t status = ::iconv(converter, &in, &remaining, &out, &available);
		if (status == static_cast<std::size_t>(-1) || remaining != 0)
		{
			output += '?';
			lossy = true;
			::iconv(converter, nullptr, nullptr, nullptr, nullptr);
		}
		else output.append(buffer, sizeof(buffer) - available);
		i = next;
	}
	::iconv_close(converter);
	result.text = std::move(output);
	result.ok = true;
	result.lossy = lossy;
	return result;
}

bool LocalTime(std::time_t time, std::tm &out) { return localtime_r(&time, &out) != nullptr; }

RenameResult RenameNoReplace(const std::filesystem::path &from, const std::filesystem::path &to)
{
#if defined(__linux__)
	// 宛先がある場合は EEXIST で失敗する。rename と競合確認を分離しない。
	if (::renameat2(AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), RENAME_NOREPLACE) == 0) return {RenameStatus::Ok, {}};
	return RenameError(errno);
#elif defined(__APPLE__)
	if (::renamex_np(from.c_str(), to.c_str(), RENAME_EXCL) == 0) return {RenameStatus::Ok, {}};
	return RenameError(errno);
#else
	// 排他的 rename が無い環境向けのフォールバック。
	// 存在確認と rename の間に競合する可能性は残る。
	std::error_code ec;
	const auto status = std::filesystem::symlink_status(to, ec);
	if (!ec && status.type() != std::filesystem::file_type::not_found)
		return {RenameStatus::DestinationExists, "移動先が既に存在します"};
	std::filesystem::rename(from, to, ec);
	if (!ec) return {RenameStatus::Ok, {}};

	RenameResult result;
	result.error = ec.message();
	result.status = ec == std::errc::cross_device_link ? RenameStatus::CrossDevice : RenameStatus::Failed;
	return result;
#endif
}
} // namespace platform
