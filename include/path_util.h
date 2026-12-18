#pragma once

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <string>
#include <string_view>

#include "platform.h"

namespace fs = std::filesystem;

inline std::string ToUtf8(const fs::path &path)
{
	const auto u8 = path.u8string();
	return {reinterpret_cast<const char *>(u8.data()), u8.size()};
}

inline fs::path PathFromUtf8(std::string_view text)
{ return fs::path(std::u8string(reinterpret_cast<const char8_t *>(text.data()), text.size())); }

inline std::string FormatSize(std::uintmax_t bytes)
{
	if (bytes < 1024) return std::to_string(bytes) + " B";
	static constexpr const char *units[] = {"B", "KB", "MB", "GB", "TB"};
	constexpr std::size_t unitCount = sizeof(units) / sizeof(units[0]);
	double value = static_cast<double>(bytes);
	std::size_t unit = 0;
	while (value >= 1024.0 && unit + 1 < unitCount)
	{
		value /= 1024.0;
		++unit;
	}
	char buffer[32];
	std::snprintf(buffer, sizeof(buffer), "%.*f %s", value < 10.0 ? 1 : 0, value, units[unit]);
	return buffer;
}

inline std::string FormatTime(const fs::file_time_type &time)
{
	using namespace std::chrono;
	if (time == fs::file_time_type::min() || time == fs::file_time_type::max()) return {};
	const auto tp = []<typename FileTime>(const FileTime &t) {
		if constexpr (requires { clock_cast<system_clock>(t); }) return clock_cast<system_clock>(t);
		else return file_clock::to_sys(t);
	}(time);
	const auto raw = system_clock::to_time_t(time_point_cast<system_clock::duration>(tp));
	std::tm local{};
	if (!platform::LocalTime(raw, local)) return {};
	char buffer[64];
	std::snprintf(buffer, sizeof(buffer), "%04d-%02d-%02d %02d:%02d", local.tm_year + 1900, local.tm_mon + 1,
				  local.tm_mday, local.tm_hour, local.tm_min);
	return buffer;
}
