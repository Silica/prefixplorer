#pragma once

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <string>

#include "SDL3-wrapper/SDL3.h"

#include "path_util.h"

// ファイラー上の動作（プレビュー / 起動）と「種類」列の表示がずれないように、
// 拡張子による分類をここへ集約する。

enum class RunnableFile
{
	None,
	Executable,
	Batch,
};

inline std::string LowerExtension(const fs::path &path)
{
	auto extension = ToUtf8(path.extension());
	std::transform(extension.begin(), extension.end(), extension.begin(),
				   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return extension;
}

// 画像プレビューで開ける形式。SDL 本体が読み込める形式に合わせる。
inline bool IsImageFile(const fs::path &path)
{
	const auto extension = LowerExtension(path);
	const int version = SDL_GetVersion();
	if (SDL_VERSIONNUM_MAJOR(version) > 3 || (SDL_VERSIONNUM_MAJOR(version) == 3 && SDL_VERSIONNUM_MINOR(version) >= 6))
	{
		return extension == ".bmp" || extension == ".png" || extension == ".jpg" || extension == ".jpeg";
	}
	return extension == ".bmp" || extension == ".png";
}

// ファイラーから開いたときに「起動」として扱う形式。
inline RunnableFile GetRunnableFile(const fs::path &path)
{
	const auto extension = LowerExtension(path);
	if (extension == ".exe") return RunnableFile::Executable;
	if (extension == ".bat" || extension == ".cmd") return RunnableFile::Batch;
	return RunnableFile::None;
}
