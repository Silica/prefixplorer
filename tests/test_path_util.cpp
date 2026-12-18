#include <doctest/doctest.h>

#include <chrono>
#include <cctype>
#include <ctime>
#include <filesystem>
#include <string>

#include "path_util.h"

TEST_CASE("FormatSize: 単位と桁数をそろえる")
{
	CHECK(FormatSize(0) == "0 B");
	CHECK(FormatSize(1) == "1 B");
	CHECK(FormatSize(1023) == "1023 B");
	CHECK(FormatSize(1024) == "1.0 KB");
	CHECK(FormatSize(1536) == "1.5 KB");
	CHECK(FormatSize(10 * 1024) == "10 KB");
	CHECK(FormatSize(1024 * 1024) == "1.0 MB");
	CHECK(FormatSize(1024 * 1024 * 1024) == "1.0 GB");
	CHECK(FormatSize(5ull * 1024ull * 1024ull * 1024ull * 1024ull) == "5.0 TB");
}

TEST_CASE("UTF-8 のパスを往復変換できる")
{
	const auto path = PathFromUtf8("テスト/ファイル.txt");
	CHECK(ToUtf8(path) == "テスト/ファイル.txt");
	CHECK(path.filename() == PathFromUtf8("ファイル.txt").filename());
}

TEST_CASE("FormatTime: 無効な時刻は空文字列にする")
{
	CHECK(FormatTime(fs::file_time_type::min()).empty());
	CHECK(FormatTime(fs::file_time_type::max()).empty());
}

TEST_CASE("FormatTime: 正常な時刻を期待形式で返す")
{
	const std::time_t raw = 1700000000; // 2023-11-14 22:13:20 UTC
	const auto tp = std::chrono::clock_cast<fs::file_time_type::clock>(std::chrono::system_clock::from_time_t(raw));
	const auto text = FormatTime(tp);
	REQUIRE(text.size() == 16);
	CHECK(text[4] == '-');
	CHECK(text[7] == '-');
	CHECK(text[10] == ' ');
	CHECK(text[13] == ':');
	for (std::size_t i = 0; i < text.size(); ++i)
	{
		if (i == 4 || i == 7 || i == 10 || i == 13) continue;
		CHECK(std::isdigit(static_cast<unsigned char>(text[i])) != 0);
	}

	// ローカルタイムへ変換した結果と一致する。
	std::tm local{};
	REQUIRE(platform::LocalTime(raw, local));
	char expected[64];
	std::snprintf(expected, sizeof(expected), "%04d-%02d-%02d %02d:%02d", local.tm_year + 1900, local.tm_mon + 1,
	              local.tm_mday, local.tm_hour, local.tm_min);
	CHECK(text == expected);
}
