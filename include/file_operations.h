#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

#include "path_util.h"

// ファイラーのドラッグ＆ドロップで使うコピー / 移動。
// 同じ名前がある場合は上書きせず、"name (2)" のような別名を使う。
namespace file_ops
{
enum class Mode
{
	Copy,
	Move,
};

struct Result
{
	std::size_t copied = 0;
	std::size_t moved = 0;
	std::vector<std::string> errors;
	// 移動先が元と同じフォルダーだったため、何もしなかった項目。
	std::vector<std::string> skipped;
};

// 進捗表示用。completed 件を処理し終え、次に current を処理する。
struct Progress
{
	std::size_t completed = 0;
	std::size_t total = 0;
	std::string current;
};

// 1 項目ずつ進められるコピー / 移動。UI は Step() をフレームごとに呼び、
// その間 progress() をダイアログへ表示する。
class TransferJob
{
  public:
	TransferJob(std::vector<fs::path> sources, const fs::path &destinationDirectory, Mode mode);

	// 1 項目を処理する。まだ処理する項目が残っていれば true。
	bool Step();

	bool Done() const { return next_ >= sources_.size(); }

	const Result &result() const { return result_; }
	const Progress &progress() const { return progress_; }
	Mode mode() const { return mode_; }

  private:
	void Process(const fs::path &source);

	std::vector<fs::path> sources_;
	fs::path destination_;
	Mode mode_;
	Result result_;
	Progress progress_;
	std::size_t next_ = 0;
};

// 進捗を気にせず一気に処理する従来の入口。テストや単発処理向け。
inline Result Transfer(const std::vector<fs::path> &sources, const fs::path &destinationDirectory, Mode mode)
{
	TransferJob job(sources, destinationDirectory, mode);
	while (job.Step()) {}
	return job.result();
}

// 単一項目の作成 / 名前変更 / 削除。UI 側はエラー文字列をダイアログに出す。
struct ActionResult
{
	bool ok = false;
	std::string error;
	fs::path path; // 作成・リネーム後の実パス
};

ActionResult CreateFile(const fs::path &directory, const std::string &name);
ActionResult CreateDirectory(const fs::path &directory, const std::string &name);
ActionResult Rename(const fs::path &target, const std::string &newName);
ActionResult Remove(const fs::path &target);
} // namespace file_ops
