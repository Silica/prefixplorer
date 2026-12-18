#include "process_job.h"

#include <algorithm>
#include <utility>

#include "platform.h"

std::shared_ptr<ProcessJob> ProcessJob::Start(std::string command, std::string workingDirectory, Mode mode,
											  std::size_t maxBufferedLines, std::string *error)
{
	auto shell = platform::MakeShellCommand(command);
	return StartProgram(std::move(shell.arguments), std::move(workingDirectory), mode, maxBufferedLines, error,
						std::move(shell.command_line));
}

std::shared_ptr<ProcessJob> ProcessJob::StartProgram(std::vector<std::string> arguments, std::string workingDirectory,
													 Mode mode, std::size_t maxBufferedLines, std::string *error,
													 std::string commandLine)
{
	if (arguments.empty() || arguments.front().empty())
	{
		if (error) *error = "実行ファイルが指定されていません";
		return nullptr;
	}

	SDL3::Properties props;
	if (!props)
	{
		if (error) *error = "プロセスの準備に失敗しました";
		return nullptr;
	}

	if (!workingDirectory.empty()) props.SetString(SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, workingDirectory);
	// Windows では args より優先され、そのまま CreateProcess に渡される。
	if (!commandLine.empty()) props.SetString(SDL_PROP_PROCESS_CREATE_CMDLINE_STRING, commandLine);
	if (mode == Mode::Foreground)
	{
		props.SetNumber(SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
		props.SetNumber(SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
		props.SetBoolean(SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
	}
	else
	{
		// 切り離したプロセスは端末も出力パイプも持たない。
		// SDL の background 指定で POSIX では init に再親化され、
		// アプリが終了してもゾンビを残さず実行を継続できる。
		props.SetBoolean(SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
	}

	std::vector<char *> args;
	args.reserve(arguments.size() + 1);
	for (auto &argument : arguments) args.push_back(argument.data());
	args.push_back(nullptr);
	props.SetPointer(SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args.data());

	auto process = std::make_unique<SDL3::Process>(props);
	if (!*process)
	{
		if (error) *error = SDL3::SDL::GetError();
		return nullptr;
	}

	return std::make_shared<ProcessJob>(std::move(process), mode, maxBufferedLines);
}

ProcessJob::~ProcessJob()
{
	// フォアグラウンド実行はタブを閉じた時点で停止する。
	// バックグラウンド実行は所有元が消えてもプロセスを残す。
	if (mode_ == Mode::Foreground) Kill();
}

bool ProcessJob::Write(std::string_view text)
{
	if (!AcceptsInput()) return false;
	inputPending_.append(text);
	return FlushInput();
}

void ProcessJob::CloseInput()
{
	if (inputClosed_ || inputCloseRequested_) return;
	if (!process_ || finished_ || !process_->Input())
	{
		inputClosed_ = true;
		return;
	}
	inputCloseRequested_ = true;
	FlushInput();
}

void ProcessJob::Pump()
{
	if (!process_ || finished_) return;
	FlushInput();

	if (!eof_)
	{
		if (!process_->Output()) { eof_ = true; }
		else
		{
			static constexpr std::size_t maxBytesPerPump = 64 * 1024;
			SDL3::TemporaryStream output = process_->Output();
			char buffer[4096];
			std::size_t budget = maxBytesPerPump;
			while (budget > 0)
			{
				const std::size_t size = output.ReadInto(buffer, std::min(sizeof(buffer), budget));
				if (size == 0) break;
				budget -= size;
				hadOutput_ = true;
				pending_.append(buffer, size);
				ExtractLines();
				// 表示側が追いつける量を超えたら、残りは次のフレームに回す。
				if (maxBufferedLines_ > 0 && lines_.size() >= maxBufferedLines_) break;
			}

			const SDL_IOStatus status = output.GetStatus();
			if (status == SDL_IO_STATUS_EOF) { eof_ = true; }
			else if (status == SDL_IO_STATUS_ERROR || status == SDL_IO_STATUS_READONLY ||
					 status == SDL_IO_STATUS_WRITEONLY)
			{
				error_ = SDL3::SDL::GetError();
				failed_ = true;
				Kill();
				return;
			}
		}
	}

	// 出力を読み切っただけでは終了とは限らないし、プロセスが終了しても
	// パイプに未読データが残っていることがある。両方を確認する。
	int exitCode = 0;
	const bool exited = process_->Wait(false, &exitCode);
	if (exited)
	{
		exitCode_ = exitCode;
		// 終了したプロセスの標準入力はもう不要。残りの出力だけ回収する。
		CloseInputNow();
		if (eof_) Finish();
	}
}

void ProcessJob::Kill()
{
	if (!process_ || finished_) return;
	process_->Kill(true);
	int exitCode = 0;
	process_->Wait(true, &exitCode);
	exitCode_ = exitCode;
	CloseInputNow();
	finished_ = true;
}

std::string ProcessJob::TakePartial()
{
	std::string result = std::move(pending_);
	pending_.clear();
	return result;
}

std::deque<std::string> ProcessJob::TakeLines(std::size_t maxLines)
{
	std::deque<std::string> result;
	const std::size_t count = std::min(maxLines, lines_.size());
	for (std::size_t i = 0; i < count; ++i)
	{
		result.push_back(std::move(lines_.front()));
		lines_.pop_front();
	}
	return result;
}

void ProcessJob::ReturnPartial(std::string_view bytes)
{
	if (bytes.empty()) return;
	// TakePartial() で抜いた未完成バイトを、次に読んだ出力の前へ戻す。
	pending_.insert(0, bytes);
}

bool ProcessJob::FlushInput()
{
	if (!process_ || finished_ || !process_->Input() || inputClosed_) return true;

	// 1 フレームで書き込む量も制限し、大量の入力でも UI を止めない。
	static constexpr std::size_t maxBytesPerCall = 64 * 1024;
	std::size_t budget = maxBytesPerCall;
	SDL3::TemporaryStream input = process_->Input();
	while (!inputPending_.empty() && budget > 0)
	{
		const std::size_t chunk = std::min(inputPending_.size(), budget);
		const std::size_t written = input.Write(inputPending_.data(), chunk);
		if (written > 0)
		{
			inputPending_.erase(0, written);
			budget -= written;
			continue;
		}

		const SDL_IOStatus status = input.GetStatus();
		if (status == SDL_IO_STATUS_NOT_READY) return true;
		// 相手が標準入力を読まなくなった場合 (終了済みなど) は、
		// 出力の回収を妨げず標準入力だけを閉じる。
		CloseInputNow();
		return false;
	}

	if (inputPending_.empty() && inputCloseRequested_) CloseInputNow();
	return true;
}

void ProcessJob::CloseInputNow()
{
	if (inputClosed_) return;
	inputClosed_ = true;
	inputCloseRequested_ = false;
	inputPending_.clear();
	if (!process_) return;

	SDL_IOStream *input = SDL_GetProcessInput(process_->get());
	if (!input) return;

	// SDL_Process は標準入力を所有し、SDL_DestroyProcess() でも同じストリームを
	// 閉じる。ここで先に閉じる場合は、プロセスのプロパティからポインタを
	// 取り除いてから SDL_CloseIO() を呼び、二重解放を避ける。
	const SDL_PropertiesID props = process_->GetProperties();
	if (!props || !SDL_SetPointerProperty(props, SDL_PROP_PROCESS_STDIN_POINTER, nullptr))
	{
		// プロパティを消せない場合はクローズを SDL に任せる。
		return;
	}

	// SDL_CloseIO は書き込み側のパイプを閉じ、相手に EOF を届ける。
	SDL_CloseIO(input);
}

void ProcessJob::ExtractLines()
{
	std::size_t begin = 0;
	while (true)
	{
		const auto end = pending_.find('\n', begin);
		if (end == std::string::npos) break;
		std::string line = pending_.substr(begin, end - begin);
		if (!line.empty() && line.back() == '\r') line.pop_back();
		PushLine(std::move(line));
		begin = end + 1;
	}
	pending_.erase(0, begin);
}

void ProcessJob::PushLine(std::string line)
{
	lines_.push_back(std::move(line));
	while (lines_.size() > maxBufferedLines_) lines_.pop_front();
}

void ProcessJob::Finish()
{
	if (!pending_.empty())
	{
		PushLine(std::move(pending_));
		pending_.clear();
	}
	CloseInputNow();
	finished_ = true;
}
