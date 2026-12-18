#include <doctest/doctest.h>

#include "process_job.h"
#include "test_support.h"
#include "text_encoding.h"

#if defined(_WIN32)
#include "path_util.h"
#endif

// ファイラーからの .bat 起動と同じく、日本語名の CP932 バッチを
// cmd.exe で実行し、CP932 のコンソール出力を復号できることを確認する。
TEST_CASE("ProcessJob::Start: 日本語名とCP932のバッチを実行できる")
{
#if defined(_WIN32)
	test_support::TempDir temp;
	const auto script = temp.path() / PathFromUtf8("日本語.bat");
	const std::string scriptContents = "@echo off\r\nchcp 932 > nul\r\necho \x93\xFA\x96\x7B\x8C\xEA\r\n";
	test_support::WriteFile(script, scriptContents);

	std::string error;
	auto job = ProcessJob::Start("\"" + ToUtf8(script.filename()) + "\"", ToUtf8(temp.path()),
								 ProcessJob::Mode::Foreground, 100, &error);
	REQUIRE_MESSAGE(job, error);

	for (int i = 0; i < 5000 && !job->Finished(); ++i)
	{
		job->Pump();
		SDL_Delay(1);
	}
	job->Pump();
	REQUIRE(job->Finished());
	CHECK_FALSE(job->Failed());
	CHECK(job->ExitCode() == 0);

	const auto lines = job->TakeLines(100);
	REQUIRE(lines.size() == 1);
	const auto decoded = text_encoding::DecodeConsole(lines.front(), TextEncoding{932}, false);
	CHECK(decoded.text == "日本語");
#endif
}
