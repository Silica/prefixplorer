#pragma once

#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>

namespace test_support
{
inline void WriteFile(const std::filesystem::path &path, std::string_view content)
{
	std::ofstream out(path, std::ios::binary);
	if (!out) throw std::runtime_error("failed to open for writing: " + path.string());
	out.write(content.data(), static_cast<std::streamsize>(content.size()));
	if (!out) throw std::runtime_error("failed to write: " + path.string());
}

inline std::string ReadFile(const std::filesystem::path &path)
{
	std::ifstream in(path, std::ios::binary);
	if (!in) throw std::runtime_error("failed to open for reading: " + path.string());
	std::ostringstream content;
	content << in.rdbuf();
	return content.str();
}

inline std::filesystem::path MakeTempDirAt(const std::filesystem::path &base)
{
	const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
	for (int attempt = 0; attempt < 1000; ++attempt)
	{
		const auto candidate = base / ("prefixplorer-tests-" + std::to_string(stamp) + "-" + std::to_string(attempt));
		std::error_code ec;
		if (std::filesystem::create_directory(candidate, ec) && !ec) return candidate;
	}
	throw std::runtime_error("failed to create a temporary directory");
}

inline std::filesystem::path MakeTempDir() { return MakeTempDirAt(std::filesystem::temp_directory_path()); }

// テストごとに独立した一時ディレクトリを用意し、終了時に再帰削除する。
class TempDir
{
  public:
	explicit TempDir(const std::filesystem::path &base = std::filesystem::temp_directory_path())
		: path_(MakeTempDirAt(base))
	{
	}
	~TempDir()
	{
		std::error_code ec;
		std::filesystem::remove_all(path_, ec);
	}

	TempDir(const TempDir &) = delete;
	TempDir &operator=(const TempDir &) = delete;

	const std::filesystem::path &path() const { return path_; }

  private:
	std::filesystem::path path_;
};
} // namespace test_support
