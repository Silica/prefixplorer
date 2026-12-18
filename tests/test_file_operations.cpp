#include <doctest/doctest.h>

#include <filesystem>
#include <system_error>

#include "file_operations.h"
#include "test_support.h"

using namespace test_support;

TEST_CASE("file_ops: コピー先に同名があれば連番を付ける")
{
	TempDir temp;
	const auto source = temp.path() / "src";
	const auto destination = temp.path() / "dst";
	std::filesystem::create_directories(source);
	std::filesystem::create_directories(destination);
	WriteFile(source / "a.txt", "new");
	WriteFile(destination / "a.txt", "old");

	const auto result = file_ops::Transfer({source / "a.txt"}, destination, file_ops::Mode::Copy);

	CHECK(result.errors.empty());
	CHECK(result.copied == 1);
	CHECK(result.moved == 0);
	CHECK(ReadFile(destination / "a.txt") == "old");
	CHECK(ReadFile(destination / "a (2).txt") == "new");
}

TEST_CASE("file_ops: フォルダーを再帰的にコピーする")
{
	TempDir temp;
	const auto source = temp.path() / "src";
	const auto destination = temp.path() / "dst";
	std::filesystem::create_directories(source / "nested");
	std::filesystem::create_directories(destination);
	WriteFile(source / "nested" / "a.txt", "content");

	const auto result = file_ops::Transfer({source}, destination, file_ops::Mode::Copy);

	CHECK(result.errors.empty());
	CHECK(result.copied == 1);
	CHECK(ReadFile(destination / "src" / "nested" / "a.txt") == "content");
}

TEST_CASE("file_ops: 移動すると元の項目が消える")
{
	TempDir temp;
	const auto source = temp.path() / "src";
	const auto destination = temp.path() / "dst";
	std::filesystem::create_directories(source);
	std::filesystem::create_directories(destination);
	WriteFile(source / "a.txt", "content");

	const auto result = file_ops::Transfer({source / "a.txt"}, destination, file_ops::Mode::Move);

	CHECK(result.errors.empty());
	CHECK(result.copied == 0);
	CHECK(result.moved == 1);
	CHECK_FALSE(std::filesystem::exists(source / "a.txt"));
	CHECK(ReadFile(destination / "a.txt") == "content");
}

TEST_CASE("file_ops: 同じフォルダーへの移動は何もしない")
{
	TempDir temp;
	const auto source = temp.path() / "src";
	std::filesystem::create_directories(source);
	WriteFile(source / "a.txt", "content");

	const auto result = file_ops::Transfer({source / "a.txt"}, source, file_ops::Mode::Move);

	CHECK(result.errors.empty());
	CHECK(result.moved == 0);
	REQUIRE(result.skipped.size() == 1);
	CHECK(std::filesystem::exists(source / "a.txt"));
}

TEST_CASE("file_ops: フォルダー自身の中へはコピーできない")
{
	TempDir temp;
	const auto source = temp.path() / "dir";
	const auto destination = source / "nested";
	std::filesystem::create_directories(destination);

	const auto result = file_ops::Transfer({source}, destination, file_ops::Mode::Copy);

	CHECK(result.copied == 0);
	REQUIRE(result.errors.size() == 1);
	CHECK_FALSE(std::filesystem::exists(destination / "dir"));
}

TEST_CASE("file_ops: コピー先が無い場合はエラーを返す")
{
	TempDir temp;
	const auto source = temp.path() / "src";
	std::filesystem::create_directories(source);
	WriteFile(source / "a.txt", "content");

	const auto result = file_ops::Transfer({source / "a.txt"}, temp.path() / "missing", file_ops::Mode::Copy);

	CHECK(result.copied == 0);
	CHECK(result.moved == 0);
	REQUIRE(result.errors.size() == 1);
}

TEST_CASE("file_ops: TransferJob は進捗を更新しながら処理する")
{
	TempDir temp;
	const auto source = temp.path() / "src";
	const auto destination = temp.path() / "dst";
	std::filesystem::create_directories(source);
	std::filesystem::create_directories(destination);
	WriteFile(source / "a.txt", "a");
	WriteFile(source / "b.txt", "b");

	file_ops::TransferJob job({source / "a.txt", source / "b.txt"}, destination, file_ops::Mode::Copy);
	CHECK_FALSE(job.Done());
	CHECK(job.progress().total == 2);
	CHECK(job.progress().completed == 0);
	CHECK(job.progress().current == "a.txt");

	REQUIRE(job.Step());
	CHECK(job.progress().completed == 1);
	CHECK(job.progress().current == "b.txt");

	REQUIRE_FALSE(job.Step());
	CHECK(job.Done());
	CHECK(job.progress().completed == 2);
	CHECK(job.progress().current.empty());
	CHECK(job.result().copied == 2);
	CHECK(job.result().errors.empty());
}

TEST_CASE("file_ops: 存在しない元項目はエラーになる")
{
	TempDir temp;
	const auto destination = temp.path() / "dst";
	std::filesystem::create_directories(destination);

	const auto result = file_ops::Transfer({temp.path() / "missing.txt"}, destination, file_ops::Mode::Copy);
	CHECK(result.copied == 0);
	REQUIRE(result.errors.size() == 1);
	CHECK_FALSE(std::filesystem::exists(destination / "missing.txt"));
}

TEST_CASE("file_ops: ディレクトリ名が衝突した場合も連番を付ける")
{
	TempDir temp;
	const auto source = temp.path() / "srcdir";
	const auto destination = temp.path() / "dst";
	std::filesystem::create_directories(source);
	std::filesystem::create_directories(destination / "srcdir");
	WriteFile(source / "inner.txt", "new");
	WriteFile(destination / "srcdir" / "inner.txt", "old");

	const auto result = file_ops::Transfer({source}, destination, file_ops::Mode::Copy);
	CHECK(result.errors.empty());
	CHECK(result.copied == 1);
	CHECK(ReadFile(destination / "srcdir" / "inner.txt") == "old");
	CHECK(ReadFile(destination / "srcdir (2)" / "inner.txt") == "new");
}

TEST_CASE("file_ops: 同名が複数ある場合は空いている番号を使う")
{
	TempDir temp;
	const auto source = temp.path() / "src";
	const auto destination = temp.path() / "dst";
	std::filesystem::create_directories(source);
	std::filesystem::create_directories(destination);
	WriteFile(source / "a.txt", "new");
	WriteFile(destination / "a.txt", "old1");
	WriteFile(destination / "a (2).txt", "old2");

	const auto result = file_ops::Transfer({source / "a.txt"}, destination, file_ops::Mode::Copy);
	CHECK(result.errors.empty());
	CHECK(ReadFile(destination / "a.txt") == "old1");
	CHECK(ReadFile(destination / "a (2).txt") == "old2");
	CHECK(ReadFile(destination / "a (3).txt") == "new");
}

TEST_CASE("file_ops: 複数項目の途中でエラーがあっても残りを処理する")
{
	TempDir temp;
	const auto source = temp.path() / "src";
	const auto destination = temp.path() / "dst";
	std::filesystem::create_directories(source);
	std::filesystem::create_directories(destination);
	WriteFile(source / "ok.txt", "ok");

	const auto result = file_ops::Transfer({temp.path() / "missing.txt", source / "ok.txt"}, destination,
	                                       file_ops::Mode::Copy);
	CHECK(result.copied == 1);
	REQUIRE(result.errors.size() == 1);
	CHECK(ReadFile(destination / "ok.txt") == "ok");
}

TEST_CASE("file_ops: rename できない移動でもコピー後に元を削除する")
{
	// current_path() と temp_directory_path() が同じボリュームだと rename が成功するため、
	// 別ボリュームを用意できない環境ではこのテストの前提が成立しない。
	// ctest の作業ディレクトリ(build)はワークスペース側のファイルシステム。
	TempDir sourceRoot(std::filesystem::current_path());
	TempDir destinationRoot(std::filesystem::temp_directory_path()); // /tmp 側（別デバイスのことが多い）
	const auto source = sourceRoot.path() / "src";
	const auto destination = destinationRoot.path() / "dst";
	std::filesystem::create_directories(source);
	std::filesystem::create_directories(destination);
	WriteFile(source / "a.txt", "content");

	// 前提: 別デバイス間で rename が失敗すること（MoveEntry のフォールバック経路を通す）。
	std::error_code renameEc;
	std::filesystem::rename(source / "a.txt", destination / "a.txt", renameEc);
	if (!renameEc)
	{
		std::error_code restoreEc;
		std::filesystem::rename(destination / "a.txt", source / "a.txt", restoreEc);
		REQUIRE_FALSE(restoreEc);
		MESSAGE("同じボリュームでは rename が成功するため、クロスボリュームのフォールバック経路は検証できません");
		return;
	}
	// rename 失敗時に何も作られていないことを確認してから本題へ。
	REQUIRE_FALSE(std::filesystem::exists(destination / "a.txt"));

	const auto result = file_ops::Transfer({source / "a.txt"}, destination, file_ops::Mode::Move);
	CHECK(result.errors.empty());
	CHECK(result.moved == 1);
	CHECK_FALSE(std::filesystem::exists(source / "a.txt"));
	CHECK(ReadFile(destination / "a.txt") == "content");
}

TEST_CASE("file_ops: rename できないディレクトリ移動も再帰コピーで成功する")
{
	TempDir sourceRoot(std::filesystem::current_path());
	TempDir destinationRoot(std::filesystem::temp_directory_path());
	const auto source = sourceRoot.path() / "dir";
	const auto destination = destinationRoot.path() / "dst";
	std::filesystem::create_directories(source / "nested");
	std::filesystem::create_directories(destination);
	WriteFile(source / "nested" / "a.txt", "content");

	const auto result = file_ops::Transfer({source}, destination, file_ops::Mode::Move);
	CHECK(result.errors.empty());
	CHECK(result.moved == 1);
	CHECK_FALSE(std::filesystem::exists(source));
	CHECK(ReadFile(destination / "dir" / "nested" / "a.txt") == "content");
}

TEST_CASE("file_ops: CreateFile は空のファイルを作成する")
{
	TempDir temp;
	const auto result = file_ops::CreateFile(temp.path(), "hello.txt");
	CHECK(result.ok);
	CHECK(result.error.empty());
	CHECK(std::filesystem::is_regular_file(temp.path() / "hello.txt"));
	CHECK(ReadFile(temp.path() / "hello.txt").empty());
}

TEST_CASE("file_ops: CreateFile は同名があると失敗する")
{
	TempDir temp;
	WriteFile(temp.path() / "hello.txt", "keep");
	const auto result = file_ops::CreateFile(temp.path(), "hello.txt");
	CHECK_FALSE(result.ok);
	CHECK_FALSE(result.error.empty());
	CHECK(ReadFile(temp.path() / "hello.txt") == "keep");
}

TEST_CASE("file_ops: CreateFile は無効な名前を拒否する")
{
	TempDir temp;
	CHECK_FALSE(file_ops::CreateFile(temp.path(), "").ok);
	CHECK_FALSE(file_ops::CreateFile(temp.path(), ".").ok);
	CHECK_FALSE(file_ops::CreateFile(temp.path(), "..").ok);
	CHECK_FALSE(file_ops::CreateFile(temp.path(), "a/b").ok);
}

TEST_CASE("file_ops: CreateDirectory はフォルダーを作成する")
{
	TempDir temp;
	const auto result = file_ops::CreateDirectory(temp.path(), "docs");
	CHECK(result.ok);
	CHECK(std::filesystem::is_directory(temp.path() / "docs"));
}

TEST_CASE("file_ops: CreateDirectory は同名があると失敗する")
{
	TempDir temp;
	std::filesystem::create_directories(temp.path() / "docs");
	const auto result = file_ops::CreateDirectory(temp.path(), "docs");
	CHECK_FALSE(result.ok);
	CHECK_FALSE(result.error.empty());
}

TEST_CASE("file_ops: Rename はファイル名を変更する")
{
	TempDir temp;
	WriteFile(temp.path() / "old.txt", "content");
	const auto result = file_ops::Rename(temp.path() / "old.txt", "new.txt");
	CHECK(result.ok);
	CHECK_FALSE(std::filesystem::exists(temp.path() / "old.txt"));
	CHECK(ReadFile(temp.path() / "new.txt") == "content");
}

TEST_CASE("file_ops: Rename はフォルダー名を変更する")
{
	TempDir temp;
	std::filesystem::create_directories(temp.path() / "old" / "nested");
	WriteFile(temp.path() / "old" / "nested" / "a.txt", "content");
	const auto result = file_ops::Rename(temp.path() / "old", "new");
	CHECK(result.ok);
	CHECK_FALSE(std::filesystem::exists(temp.path() / "old"));
	CHECK(ReadFile(temp.path() / "new" / "nested" / "a.txt") == "content");
}

TEST_CASE("file_ops: Rename は衝突先があると失敗する")
{
	TempDir temp;
	WriteFile(temp.path() / "a.txt", "a");
	WriteFile(temp.path() / "b.txt", "b");
	const auto result = file_ops::Rename(temp.path() / "a.txt", "b.txt");
	CHECK_FALSE(result.ok);
	CHECK(ReadFile(temp.path() / "a.txt") == "a");
	CHECK(ReadFile(temp.path() / "b.txt") == "b");
}

TEST_CASE("file_ops: Rename は無効な名前を拒否する")
{
	TempDir temp;
	WriteFile(temp.path() / "a.txt", "a");
	CHECK_FALSE(file_ops::Rename(temp.path() / "a.txt", "").ok);
	CHECK_FALSE(file_ops::Rename(temp.path() / "a.txt", "..").ok);
	CHECK_FALSE(file_ops::Rename(temp.path() / "a.txt", "x/y").ok);
	CHECK(ReadFile(temp.path() / "a.txt") == "a");
}

TEST_CASE("file_ops: Remove はファイルを削除する")
{
	TempDir temp;
	WriteFile(temp.path() / "a.txt", "content");
	const auto result = file_ops::Remove(temp.path() / "a.txt");
	CHECK(result.ok);
	CHECK_FALSE(std::filesystem::exists(temp.path() / "a.txt"));
}

TEST_CASE("file_ops: Remove はフォルダーを再帰削除する")
{
	TempDir temp;
	std::filesystem::create_directories(temp.path() / "dir" / "nested");
	WriteFile(temp.path() / "dir" / "nested" / "a.txt", "content");
	const auto result = file_ops::Remove(temp.path() / "dir");
	CHECK(result.ok);
	CHECK_FALSE(std::filesystem::exists(temp.path() / "dir"));
}

TEST_CASE("file_ops: Remove は存在しない項目で失敗する")
{
	TempDir temp;
	const auto result = file_ops::Remove(temp.path() / "missing.txt");
	CHECK_FALSE(result.ok);
	CHECK_FALSE(result.error.empty());
}

TEST_CASE("file_ops: CreateFile は空のファイルを作成する")
{
	TempDir temp;
	const auto result = file_ops::CreateFile(temp.path(), "hello.txt");
	CHECK(result.ok);
	CHECK(result.error.empty());
	CHECK(std::filesystem::is_regular_file(temp.path() / "hello.txt"));
	CHECK(ReadFile(temp.path() / "hello.txt").empty());
}

TEST_CASE("file_ops: CreateFile は同名があると失敗する")
{
	TempDir temp;
	WriteFile(temp.path() / "hello.txt", "keep");
	const auto result = file_ops::CreateFile(temp.path(), "hello.txt");
	CHECK_FALSE(result.ok);
	CHECK_FALSE(result.error.empty());
	CHECK(ReadFile(temp.path() / "hello.txt") == "keep");
}

TEST_CASE("file_ops: CreateFile は無効な名前を拒否する")
{
	TempDir temp;
	CHECK_FALSE(file_ops::CreateFile(temp.path(), "").ok);
	CHECK_FALSE(file_ops::CreateFile(temp.path(), ".").ok);
	CHECK_FALSE(file_ops::CreateFile(temp.path(), "..").ok);
	CHECK_FALSE(file_ops::CreateFile(temp.path(), "a/b").ok);
}

TEST_CASE("file_ops: CreateDirectory はフォルダーを作成する")
{
	TempDir temp;
	const auto result = file_ops::CreateDirectory(temp.path(), "docs");
	CHECK(result.ok);
	CHECK(std::filesystem::is_directory(temp.path() / "docs"));
}

TEST_CASE("file_ops: CreateDirectory は同名があると失敗する")
{
	TempDir temp;
	std::filesystem::create_directories(temp.path() / "docs");
	const auto result = file_ops::CreateDirectory(temp.path(), "docs");
	CHECK_FALSE(result.ok);
	CHECK_FALSE(result.error.empty());
}

TEST_CASE("file_ops: Rename はファイル名を変更する")
{
	TempDir temp;
	WriteFile(temp.path() / "old.txt", "content");
	const auto result = file_ops::Rename(temp.path() / "old.txt", "new.txt");
	CHECK(result.ok);
	CHECK_FALSE(std::filesystem::exists(temp.path() / "old.txt"));
	CHECK(ReadFile(temp.path() / "new.txt") == "content");
}

TEST_CASE("file_ops: Rename はフォルダー名を変更する")
{
	TempDir temp;
	std::filesystem::create_directories(temp.path() / "old" / "nested");
	WriteFile(temp.path() / "old" / "nested" / "a.txt", "content");
	const auto result = file_ops::Rename(temp.path() / "old", "new");
	CHECK(result.ok);
	CHECK_FALSE(std::filesystem::exists(temp.path() / "old"));
	CHECK(ReadFile(temp.path() / "new" / "nested" / "a.txt") == "content");
}

TEST_CASE("file_ops: Rename は衝突先があると失敗する")
{
	TempDir temp;
	WriteFile(temp.path() / "a.txt", "a");
	WriteFile(temp.path() / "b.txt", "b");
	const auto result = file_ops::Rename(temp.path() / "a.txt", "b.txt");
	CHECK_FALSE(result.ok);
	CHECK(ReadFile(temp.path() / "a.txt") == "a");
	CHECK(ReadFile(temp.path() / "b.txt") == "b");
}

TEST_CASE("file_ops: Rename は無効な名前を拒否する")
{
	TempDir temp;
	WriteFile(temp.path() / "a.txt", "a");
	CHECK_FALSE(file_ops::Rename(temp.path() / "a.txt", "").ok);
	CHECK_FALSE(file_ops::Rename(temp.path() / "a.txt", "..").ok);
	CHECK_FALSE(file_ops::Rename(temp.path() / "a.txt", "x/y").ok);
	CHECK(ReadFile(temp.path() / "a.txt") == "a");
}

TEST_CASE("file_ops: Remove はファイルを削除する")
{
	TempDir temp;
	WriteFile(temp.path() / "a.txt", "content");
	const auto result = file_ops::Remove(temp.path() / "a.txt");
	CHECK(result.ok);
	CHECK_FALSE(std::filesystem::exists(temp.path() / "a.txt"));
}

TEST_CASE("file_ops: Remove はフォルダーを再帰削除する")
{
	TempDir temp;
	std::filesystem::create_directories(temp.path() / "dir" / "nested");
	WriteFile(temp.path() / "dir" / "nested" / "a.txt", "content");
	const auto result = file_ops::Remove(temp.path() / "dir");
	CHECK(result.ok);
	CHECK_FALSE(std::filesystem::exists(temp.path() / "dir"));
}

TEST_CASE("file_ops: Remove は存在しない項目で失敗する")
{
	TempDir temp;
	const auto result = file_ops::Remove(temp.path() / "missing.txt");
	CHECK_FALSE(result.ok);
	CHECK_FALSE(result.error.empty());
}
