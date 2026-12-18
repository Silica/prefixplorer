#include <doctest/doctest.h>

#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

#include "platform.h"
#include "test_support.h"

TEST_CASE("platform: InspectPath はファイルの属性をまとめて取得する")
{
	test_support::TempDir temp;
	const auto file = temp.path() / "file.txt";
	const auto dir = temp.path() / "dir";
	test_support::WriteFile(file, "abc");
	std::filesystem::create_directory(dir);

	platform::FileAttributes attributes;
	REQUIRE(platform::InspectPath(file, attributes));
	CHECK_FALSE(attributes.isSymlink);
	CHECK_FALSE(attributes.isDirectory);
	CHECK(attributes.isRegularFile);
	CHECK(attributes.hasSize);
	CHECK(attributes.size == 3);
	CHECK(attributes.hasModifiedTime);

	platform::FileAttributes dirAttributes;
	REQUIRE(platform::InspectPath(dir, dirAttributes));
	CHECK(dirAttributes.isDirectory);
	CHECK_FALSE(dirAttributes.isRegularFile);
	CHECK_FALSE(dirAttributes.hasSize);

	const auto link = temp.path() / "link.txt";
	std::error_code ec;
	std::filesystem::create_symlink(file, link, ec);
	if (!ec)
	{
		platform::FileAttributes linkAttributes;
		REQUIRE(platform::InspectPath(link, linkAttributes));
		CHECK(linkAttributes.isSymlink);
		CHECK(linkAttributes.isRegularFile);
		CHECK(linkAttributes.hasSize);
		CHECK(linkAttributes.size == 3);
	}
}

TEST_CASE("platform: シェル起動情報を組み立てる")
{
	const auto shell = platform::MakeShellCommand("echo hello");
#if defined(_WIN32)
	CHECK(shell.arguments == std::vector<std::string>{"cmd", "/C", "echo hello"});
	CHECK(shell.command_line == "cmd /C echo hello");
#else
	CHECK(shell.arguments == std::vector<std::string>{"/bin/sh", "-c", "echo hello"});
	CHECK(shell.command_line.empty());
#endif
}

TEST_CASE("platform: 標準入力の改行コードを返す")
{
#if defined(_WIN32)
	CHECK(std::string(platform::LineEnding()) == "\r\n");
#else
	CHECK(std::string(platform::LineEnding()) == "\n");
#endif
}

TEST_CASE("platform: time_t をローカル時刻へ変換できる")
{
	std::tm local{};
	CHECK(platform::LocalTime(std::time(nullptr), local));
}

TEST_CASE("platform: 排他的 rename は空いている宛先へ移動する")
{
	test_support::TempDir temp;
	const auto from = temp.path() / "from.txt";
	const auto to = temp.path() / "to.txt";
	test_support::WriteFile(from, "from");

	const auto result = platform::RenameNoReplace(from, to);

	CHECK(result.status == platform::RenameStatus::Ok);
	CHECK_FALSE(std::filesystem::exists(from));
	CHECK(test_support::ReadFile(to) == "from");
}

TEST_CASE("platform: 排他的 rename は既存の宛先を上書きしない")
{
	test_support::TempDir temp;
	const auto from = temp.path() / "from.txt";
	const auto to = temp.path() / "to.txt";
	test_support::WriteFile(from, "from");
	test_support::WriteFile(to, "to");

	const auto result = platform::RenameNoReplace(from, to);

	CHECK(result.status == platform::RenameStatus::DestinationExists);
	CHECK(test_support::ReadFile(from) == "from");
	CHECK(test_support::ReadFile(to) == "to");
}

TEST_CASE("platform: 排他的 rename は既存ディレクトリを上書きしない")
{
	test_support::TempDir temp;
	const auto from = temp.path() / "from";
	const auto to = temp.path() / "to";
	std::filesystem::create_directory(from);
	std::filesystem::create_directory(to);
	test_support::WriteFile(from / "a.txt", "from");
	test_support::WriteFile(to / "b.txt", "to");

	const auto result = platform::RenameNoReplace(from, to);

	CHECK(result.status == platform::RenameStatus::DestinationExists);
	CHECK(std::filesystem::exists(from / "a.txt"));
	CHECK(std::filesystem::exists(to / "b.txt"));
}
