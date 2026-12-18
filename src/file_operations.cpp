#include "file_operations.h"

#include <system_error>
#include <utility>

#include "SDL3-wrapper/SDL3.h"
#include "platform.h"

namespace file_ops
{
namespace
{
fs::path AbsoluteNormalized(const fs::path &path)
{
	std::error_code ec;
	auto result = fs::weakly_canonical(path, ec);
	if (ec)
	{
		ec.clear();
		result = fs::absolute(path, ec);
	}
	return ec ? path.lexically_normal() : result.lexically_normal();
}

bool IsSamePath(const fs::path &a, const fs::path &b)
{
	std::error_code ec;
	const bool same = fs::equivalent(a, b, ec);
	if (!ec) return same;
	return AbsoluteNormalized(a) == AbsoluteNormalized(b);
}

// candidate が parent 自身、またはその子孫かどうか。
// 既存パス同士は equivalent で比べ、大文字小文字やシンボリックリンクの違いも吸収する。
bool IsSameOrInside(const fs::path &candidate, const fs::path &parent)
{
	auto current = AbsoluteNormalized(candidate);
	const auto root = AbsoluteNormalized(parent);
	while (true)
	{
		if (IsSamePath(current, root)) return true;
		const auto next = current.parent_path();
		if (next == current) break;
		current = next;
	}
	return false;
}

fs::path WithSuffix(const fs::path &name, int number)
{
	const auto stem = name.stem().u8string();
	const auto extension = name.extension().u8string();
	const auto suffix = std::to_string(number);
	std::u8string result = stem;
	result += u8" (";
	for (const char c : suffix) result += static_cast<char8_t>(c);
	result += u8")";
	result += extension;
	return fs::path(result);
}

// 壊れたシンボリックリンクも「存在する」とみなす。上書きを避けるため。
bool Exists(const fs::path &path)
{
	std::error_code ec;
	const auto status = fs::symlink_status(path, ec);
	return status.type() != fs::file_type::not_found;
}

fs::path UniqueDestination(const fs::path &directory, const fs::path &name)
{
	auto candidate = directory / name;
	if (!Exists(candidate)) return candidate;

	// 衝突する限り連番を増やす。極端に多い衝突は諦めて失敗させる。
	static constexpr int maxAttempts = 10000;
	for (int attempt = 2; attempt < maxAttempts; ++attempt)
	{
		candidate = directory / WithSuffix(name, attempt);
		if (!Exists(candidate)) return candidate;
	}
	return {};
}

bool CopyEntry(const fs::path &source, const fs::path &destination, std::error_code &error)
{
	error.clear();
	fs::copy(source, destination, fs::copy_options::recursive | fs::copy_options::copy_symlinks, error);
	return !error;
}

void RemovePartial(const fs::path &path)
{
	std::error_code ec;
	fs::remove_all(path, ec);
}

// コピー失敗時の後始末。宛先が既にあった場合は、自分が作ったものではないので消さない。
void RemovePartialOnCopyFailure(const fs::path &path, const std::error_code &error)
{
	if (error != std::errc::file_exists) RemovePartial(path);
}

bool MoveEntry(const fs::path &source, const fs::path &destination, std::string &error)
{
	// 存在確認と rename を分離しない。宛先が競合して作られた場合は失敗し、上書きしない。
	const auto renamed = platform::RenameNoReplace(source, destination);
	if (renamed.status == platform::RenameStatus::Ok) return true;
	if (renamed.status == platform::RenameStatus::DestinationExists)
	{
		error = "移動先に同名の項目が既にあります";
		return false;
	}

	// 別ボリュームなどで rename できない場合は、コピーしてから元を削除する。
	// コピー失敗時は中途半端な宛先を残さない。コピー成功後に元の削除だけ
	// 失敗した場合は、完成済みの宛先を消さずエラーとして報告する。
	std::error_code copyError;
	if (!CopyEntry(source, destination, copyError))
	{
		RemovePartialOnCopyFailure(destination, copyError);
		error = copyError.message();
		return false;
	}

	std::error_code removeEc;
	fs::remove_all(source, removeEc);
	if (removeEc)
	{
		error = "コピーは完了しましたが元の項目を削除できません（元の項目が残っています）: " + removeEc.message();
		return false;
	}
	return true;
}
} // namespace

TransferJob::TransferJob(std::vector<fs::path> sources, const fs::path &destinationDirectory, Mode mode)
	: sources_(std::move(sources)), destination_(AbsoluteNormalized(destinationDirectory)), mode_(mode)
{
	progress_.total = sources_.size();
	std::error_code ec;
	if (!fs::is_directory(destinationDirectory, ec))
	{
		result_.errors.push_back("コピー先のフォルダーがありません: " + ToUtf8(destinationDirectory));
		next_ = sources_.size();
		return;
	}
	if (!sources_.empty()) progress_.current = ToUtf8(sources_.front().filename());
}

bool TransferJob::Step()
{
	if (Done()) return false;
	Process(sources_[next_]);
	++next_;
	progress_.completed = next_;
	progress_.current = next_ < sources_.size() ? ToUtf8(sources_[next_].filename()) : std::string{};
	return next_ < sources_.size();
}

void TransferJob::Process(const fs::path &source)
{
	std::error_code ec;
	const auto sourceStatus = fs::symlink_status(source, ec);
	if (ec || sourceStatus.type() == fs::file_type::not_found)
	{
		result_.errors.push_back("項目がありません: " + ToUtf8(source));
		return;
	}

	// 同じフォルダーへの移動は何もせず、通知できるよう記録する。コピーは複製を作る。
	if (mode_ == Mode::Move && IsSamePath(source.parent_path(), destination_))
	{
		result_.skipped.push_back(ToUtf8(source.filename()));
		return;
	}

	// フォルダー自身やその子孫へはコピー / 移動できない。
	// シンボリックリンクはリンク自体を運ぶので対象外。
	if (sourceStatus.type() == fs::file_type::directory && IsSameOrInside(destination_, source))
	{
		result_.errors.push_back("フォルダー自身の中へはコピー / 移動できません: " + ToUtf8(source.filename()));
		return;
	}

	const auto name = source.filename();
	if (name.empty())
	{
		result_.errors.push_back("名前のない項目はコピー / 移動できません: " + ToUtf8(source));
		return;
	}
	const auto target = UniqueDestination(destination_, name);
	if (target.empty())
	{
		result_.errors.push_back("コピー先の名前を決められません: " + ToUtf8(name));
		return;
	}

	std::string error;
	if (mode_ == Mode::Copy)
	{
		std::error_code copyError;
		if (CopyEntry(source, target, copyError)) ++result_.copied;
		else
		{
			RemovePartialOnCopyFailure(target, copyError);
			result_.errors.push_back(ToUtf8(name) + ": " + copyError.message());
		}
	}
	else
	{
		if (MoveEntry(source, target, error)) ++result_.moved;
		else result_.errors.push_back(ToUtf8(name) + ": " + error);
	}
}

ActionResult CreateFile(const fs::path &directory, const std::string &name)
{
	ActionResult result;
	if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos ||
		name.find('\\') != std::string::npos)
	{
		result.error = "無効な名前です: " + name;
		return result;
	}
	const auto target = directory / PathFromUtf8(name);
	std::error_code ec;
	if (fs::exists(fs::symlink_status(target, ec)))
	{
		result.error = "同じ名前の項目が既にあります: " + name;
		return result;
	}
	// O_EXCL 相当: 既存なら失敗。親ディレクトリは存在している前提。
	SDL3::Stream stream(ToUtf8(target), "wx");
	if (!stream)
	{
		result.error = std::string("ファイルを作成できません: ") + SDL_GetError();
		return result;
	}
	result.ok = true;
	result.path = target;
	return result;
}

ActionResult CreateDirectory(const fs::path &directory, const std::string &name)
{
	ActionResult result;
	if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos ||
		name.find('\\') != std::string::npos)
	{
		result.error = "無効な名前です: " + name;
		return result;
	}
	const auto target = directory / PathFromUtf8(name);
	std::error_code ec;
	if (fs::exists(fs::symlink_status(target, ec)))
	{
		result.error = "同じ名前の項目が既にあります: " + name;
		return result;
	}
	fs::create_directory(target, ec);
	if (ec)
	{
		result.error = "フォルダーを作成できません: " + ec.message();
		return result;
	}
	result.ok = true;
	result.path = target;
	return result;
}

ActionResult Rename(const fs::path &target, const std::string &newName)
{
	ActionResult result;
	if (newName.empty() || newName == "." || newName == ".." || newName.find('/') != std::string::npos ||
		newName.find('\\') != std::string::npos)
	{
		result.error = "無効な名前です: " + newName;
		return result;
	}
	std::error_code ec;
	const auto status = fs::symlink_status(target, ec);
	if (ec || status.type() == fs::file_type::not_found)
	{
		result.error = "項目がありません: " + ToUtf8(target.filename());
		return result;
	}
	const auto destination = target.parent_path() / PathFromUtf8(newName);
	if (destination == target)
	{
		result.ok = true;
		result.path = destination;
		return result;
	}

	// 存在確認と rename を分離しない。宛先が競合して作られた場合は失敗し、上書きしない。
	const auto renamed = platform::RenameNoReplace(target, destination);
	if (renamed.status == platform::RenameStatus::DestinationExists)
	{
		result.error = "同じ名前の項目が既にあります: " + newName;
		return result;
	}
	if (renamed.status != platform::RenameStatus::Ok)
	{
		result.error = "名前を変更できません: " + renamed.error;
		return result;
	}
	result.ok = true;
	result.path = destination;
	return result;
}

ActionResult Remove(const fs::path &target)
{
	ActionResult result;
	std::error_code ec;
	const auto status = fs::symlink_status(target, ec);
	if (ec || status.type() == fs::file_type::not_found)
	{
		result.error = "項目がありません: " + ToUtf8(target.filename());
		return result;
	}
	if (status.type() == fs::file_type::directory)
	{
		fs::remove_all(target, ec);
		if (ec)
		{
			result.error = "削除できません: " + ec.message();
			return result;
		}
	}
	else
	{
		fs::remove(target, ec);
		if (ec)
		{
			result.error = "削除できません: " + ec.message();
			return result;
		}
	}
	result.ok = true;
	result.path = target;
	return result;
}
} // namespace file_ops
