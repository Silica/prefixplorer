#pragma once

#include <cstddef>
#include <deque>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "SDL3-wrapper/SDL3.h"

// 外部コマンド1つ分の実行状態。
// スレッドは使わず、毎フレームの Pump() でノンブロッキングに出力を回収する。
// shared_ptr で共有できるため、コマンドプロンプトのタブを閉じても
// バックグラウンド実行のジョブだけを残すことができる。
class ProcessJob
{
  public:
	enum class Mode
	{
		Foreground, // プロンプトが所有する。タブを閉じると Kill する。
		Background, // プロンプトから切り離す。タブを閉じても Kill しない。
	};

	// プロセスを起動する。失敗時は nullptr を返し、error に理由を入れる。
	static std::shared_ptr<ProcessJob> Start(std::string command, std::string workingDirectory, Mode mode,
											 std::size_t maxBufferedLines, std::string *error = nullptr);
	// commandLine を指定すると、Windows では引数から組み立てた文字列ではなく
	// そのまま CreateProcess へ渡す (cmd.exe など独自の引用符解釈をするプログラム用)。
	// Windows 以外では無視され、arguments が使われる。
	static std::shared_ptr<ProcessJob> StartProgram(std::vector<std::string> arguments, std::string workingDirectory,
													Mode mode, std::size_t maxBufferedLines,
													std::string *error = nullptr, std::string commandLine = {});

	ProcessJob(std::unique_ptr<SDL3::Process> process, Mode mode, std::size_t maxBufferedLines)
		: process_(std::move(process)), mode_(mode), maxBufferedLines_(maxBufferedLines)
	{
	}
	ProcessJob(const ProcessJob &) = delete;
	ProcessJob &operator=(const ProcessJob &) = delete;
	~ProcessJob();

	// 標準入力に書き込む。書き切れなかった分はバッファして次の Pump() で送る。
	bool Write(std::string_view text);

	// 標準入力の終端 (EOF) を送る。書き残しがある場合は、
	// すべて送り終えてから閉じる。
	void CloseInput();

	bool AcceptsInput() const
	{ return process_ && !finished_ && process_->Input() && !inputClosed_ && !inputCloseRequested_; }
	bool IsInputClosed() const { return inputClosed_; }
	bool HasPendingInput() const { return !inputPending_.empty(); }

	// 毎フレーム呼ぶ。読み取り量を制限し、UI を止めない。
	void Pump();

	// 明示的に停止する。Kill 後は終了を待ってからプロセスを破棄する。
	void Kill();

	bool IsRunning() const { return process_ && !finished_; }
	bool Finished() const { return finished_; }
	bool Failed() const { return failed_; }
	bool HadOutput() const { return hadOutput_; }
	bool IsBackground() const { return mode_ == Mode::Background; }
	int ExitCode() const { return exitCode_; }
	const std::string &Error() const { return error_; }

	// 改行待ちの途中行。
	const std::string &PartialLine() const { return pending_; }

	// 途中行を確定させて取り出す。画面に表示済みの途中行を、
	// 後から同じ内容で二重に表示しないために使う。
	std::string TakePartial();

	// TakePartial() で取り出した途中行のうち、まだ消費していない末尾を戻す。
	// 次回の Pump/CollectOutput で続きのバイトと結合される。
	void ReturnPartial(std::string_view bytes);

	// UI 側が表示する確定行を最大 maxLines 行だけ取り出す。
	std::deque<std::string> TakeLines(std::size_t maxLines);

	bool HasBufferedLines() const { return !lines_.empty(); }

  private:
	bool FlushInput();
	void CloseInputNow();
	void ExtractLines();
	void PushLine(std::string line);
	void Finish();

	std::unique_ptr<SDL3::Process> process_;
	Mode mode_ = Mode::Foreground;
	std::size_t maxBufferedLines_ = 1000;
	std::deque<std::string> lines_;
	std::string pending_;
	std::string inputPending_;
	std::string error_;
	bool eof_ = false;
	bool finished_ = false;
	bool failed_ = false;
	bool hadOutput_ = false;
	bool inputClosed_ = false;
	bool inputCloseRequested_ = false;
	int exitCode_ = 0;
};
