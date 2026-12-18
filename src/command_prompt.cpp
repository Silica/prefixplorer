#include "command_prompt.h"

#include <algorithm>
#include <cctype>
#include <initializer_list>
#include <system_error>
#include <utility>

#include "directory_model.h"
#include "path_util.h"
#include "platform.h"
#include "settings.h"
#include "theme.h"

namespace
{
bool EqualsIgnoreCase(std::string_view a, std::string_view b)
{
	if (a.size() != b.size()) return false;
	for (std::size_t i = 0; i < a.size(); ++i)
	{
		if (LowerAscii(static_cast<unsigned char>(a[i])) != LowerAscii(static_cast<unsigned char>(b[i]))) return false;
	}
	return true;
}

// コマンド名の後ろのトークンを先頭から消費する。
// オプションと位置引数の解釈を共通化し、範囲外アクセスを防ぐ。
class ArgumentCursor
{
  public:
	explicit ArgumentCursor(const std::vector<std::string> &tokens, std::size_t index = 1)
		: tokens_(tokens), index_(index)
	{
	}

	bool Empty() const { return index_ >= tokens_.size(); }
	std::size_t Remaining() const { return tokens_.size() - index_; }

	// 現在のトークンが指定したオプション名のいずれかなら消費して true を返す。
	bool AcceptOption(std::initializer_list<std::string_view> names)
	{
		if (Empty()) return false;
		for (const auto name : names)
		{
			if (!EqualsIgnoreCase(tokens_[index_], name)) continue;
			++index_;
			return true;
		}
		return false;
	}

	// 現在のトークンを返して消費する。呼び出し前に !Empty() が必要。
	const std::string &Take() { return tokens_[index_++]; }

  private:
	const std::vector<std::string> &tokens_;
	std::size_t index_;
};

bool IsValidPanelTarget(std::string_view target, bool allowCurrent)
{
	return target == "active" || target == "l" || target == "r" || target == "b" || target == "1" || target == "2" ||
		   target == "3" || (allowCurrent && target == "current");
}
} // namespace

std::string CommandPrompt::AsciiLower(std::string_view text)
{
	std::string result(text);
	for (char &c : result) c = static_cast<char>(LowerAscii(static_cast<unsigned char>(c)));
	return result;
}

std::string_view CommandPrompt::Trim(std::string_view text)
{
	const auto first = text.find_first_not_of(" \t\r\n");
	if (first == std::string_view::npos) return {};
	const auto last = text.find_last_not_of(" \t\r\n");
	return text.substr(first, last - first + 1);
}

std::string CommandPrompt::StripQuotes(std::string_view text)
{
	if (text.size() >= 2 &&
		((text.front() == '"' && text.back() == '"') || (text.front() == '\'' && text.back() == '\'')))
		return std::string(text.substr(1, text.size() - 2));
	return std::string(text);
}

fs::path CommandPrompt::FromUtf8(std::string_view text)
{ return fs::path(std::u8string(reinterpret_cast<const char8_t *>(text.data()), text.size())); }

std::string CommandPrompt::QuotedPath(const fs::path &path)
{
	const auto text = ToUtf8(path);
	if (text.find_first_of(" \t\"'") == std::string::npos) return text;
	std::string quoted = "\"";
	for (const char c : text)
	{
		if (c == '"') quoted += '\\';
		quoted += c;
	}
	quoted += '"';
	return quoted;
}

fs::path CommandPrompt::Home() const
{
	const char *home = SDL_getenv("USERPROFILE");
	if (!home) home = SDL_getenv("HOME");
	return home && *home ? FromUtf8(home) : cwd_;
}

fs::path CommandPrompt::Resolve(std::string_view argument) const
{
	std::string text = StripQuotes(argument);
	if (!text.empty() && text[0] == '~')
	{
		const auto home = Home();
		if (text.size() == 1) return home;
		if (text[1] == '/' || text[1] == '\\') return home / FromUtf8(text.substr(2));
	}
	const fs::path path = FromUtf8(text);
	if (path.empty()) return cwd_;
	if (path.is_absolute()) return path.lexically_normal();

	std::error_code ec;
	const auto candidate = cwd_ / path;
	const auto absolute = fs::absolute(candidate, ec);
	return ec ? candidate.lexically_normal() : absolute.lexically_normal();
}

std::vector<std::string> CommandPrompt::Tokenize(std::string_view line)
{
	std::vector<std::string> tokens;
	std::string current;
	bool inToken = false;
	bool single = false;
	bool doubleQuote = false;
	for (std::size_t i = 0; i < line.size(); ++i)
	{
		const char c = line[i];
		if (c == '\\' && i + 1 < line.size() && !single &&
			(line[i + 1] == '"' || line[i + 1] == '\\' || std::isspace(static_cast<unsigned char>(line[i + 1]))))
		{
			current += line[++i];
			inToken = true;
			continue;
		}
		if (c == '\'' && !doubleQuote)
		{
			single = !single;
			inToken = true;
			continue;
		}
		if (c == '"' && !single)
		{
			doubleQuote = !doubleQuote;
			inToken = true;
			continue;
		}
		if (!single && !doubleQuote && std::isspace(static_cast<unsigned char>(c)))
		{
			if (inToken)
			{
				tokens.push_back(current);
				current.clear();
				inToken = false;
			}
			continue;
		}
		current += c;
		inToken = true;
	}
	if (inToken) tokens.push_back(current);
	return tokens;
}

int CommandPrompt::LineHeight(SDL3::TTF::Font *font)
{
	const auto &cfg = config::Current();
	return config::LineHeight(font, cfg.lineGap, cfg.minLineHeight, cfg.fallbackLineHeight);
}

ui::Count CommandPrompt::PageRows(const SDL3::Rect &area, SDL3::TTF::Font *font)
{ return std::max<ui::Count>(1, ui::CountRows(area.rect.h - pageReserveHeight, LineHeight(font))); }

std::string CommandPrompt::PromptText() const { return IsRunning() ? "stdin> " : ToUtf8(cwd_) + "> "; }

std::size_t CommandPrompt::LineBuffer::PhysicalIndex(std::size_t logicalIndex) const
{ return (first_ + logicalIndex) % storage_.size(); }

void CommandPrompt::LineBuffer::clear()
{
	for (std::size_t i = 0; i < size_; ++i) storage_[PhysicalIndex(i)] = Line{};
	first_ = 0;
	size_ = 0;
}

void CommandPrompt::LineBuffer::DropFront(std::size_t count)
{
	if (count == 0) return;
	count = std::min(count, size_);
	for (std::size_t i = 0; i < count; ++i) storage_[PhysicalIndex(i)] = Line{};
	if (size_ == count)
	{
		first_ = 0;
		size_ = 0;
		return;
	}
	first_ = PhysicalIndex(count);
	size_ -= count;
}

void CommandPrompt::LineBuffer::Grow(std::size_t limit)
{
	const auto oldCapacity = storage_.size();
	std::size_t newCapacity = oldCapacity == 0 ? 8 : oldCapacity;
	if (newCapacity > limit) newCapacity = limit;
	while (newCapacity <= size_ && newCapacity < limit) newCapacity = newCapacity > limit / 2 ? limit : newCapacity * 2;
	if (newCapacity <= size_) newCapacity = size_ + 1;

	std::vector<Line> expanded(newCapacity);
	for (std::size_t i = 0; i < size_; ++i) expanded[i] = std::move(storage_[PhysicalIndex(i)]);
	storage_.swap(expanded);
	first_ = 0;
}

void CommandPrompt::LineBuffer::push_back(Line line, std::size_t limit)
{
	if (limit == 0)
	{
		clear();
		return;
	}
	if (size_ > limit) DropFront(size_ - limit);
	if (size_ == limit) DropFront(1);
	if (storage_.size() <= size_) Grow(limit);
	storage_[PhysicalIndex(size_)] = std::move(line);
	++size_;
}

void CommandPrompt::LineBuffer::pop_back()
{
	if (size_ == 0) return;
	storage_[PhysicalIndex(size_ - 1)] = Line{};
	--size_;
	if (size_ == 0) first_ = 0;
}

CommandPrompt::Line &CommandPrompt::LineBuffer::back() { return storage_[PhysicalIndex(size_ - 1)]; }

const CommandPrompt::Line &CommandPrompt::LineBuffer::back() const { return storage_[PhysicalIndex(size_ - 1)]; }

CommandPrompt::Line &CommandPrompt::LineBuffer::operator[](std::size_t index) { return storage_[PhysicalIndex(index)]; }

const CommandPrompt::Line &CommandPrompt::LineBuffer::operator[](std::size_t index) const
{ return storage_[PhysicalIndex(index)]; }

void CommandPrompt::AddLine(std::string text, LineKind kind)
{
	lines_.push_back({std::move(text), kind}, config::Current().outputLineLimit);
	scrollToBottom_ = true;
}

void CommandPrompt::ScrollOutput(ui::Delta lines)
{
	scroll_ = ui::Shift(scroll_, lines, lines_.size());
	scrollToBottom_ = false;
}

void CommandPrompt::RunExternal(const std::string &command, ProcessJob::Mode mode)
{
	consoleEncoding_ = config::Current().textEncoding;
	std::string error;
	auto job = ProcessJob::Start(command, ToUtf8(cwd_), mode, config::Current().outputLineLimit, &error);
	if (!job)
	{
		AddLine("コマンドを開始できません: " + error, LineKind::Error);
		return;
	}
	if (mode == ProcessJob::Mode::Background)
	{
		// ジョブを手放しても ProcessJob はバックグラウンドのプロセスを Kill しない。
		AddLine("バックグラウンドで開始しました", LineKind::Info);
		return;
	}
	process_ = std::move(job);
}

void CommandPrompt::CollectOutput(std::size_t maxLines)
{
	if (!process_) return;

	process_->Pump();

	auto completed = process_->TakeLines(maxLines);
	const bool drained = !process_->HasBufferedLines();
	const std::string partial = drained ? process_->PartialLine() : std::string{};
	const bool finished = process_->Finished() && drained;
	const bool failed = process_->Failed() && drained;
	const bool hadOutput = process_->HadOutput();
	const int exitCode = process_->ExitCode();
	const std::string error = process_->Error();

	if (partialLineShown_)
	{
		// 直前まで表示していた未完了行を、確定した行または新しい未完了行で置き換える。
		if (!lines_.empty()) lines_.pop_back();
		partialLineShown_ = false;
	}
	for (auto &line : completed) AddLine(text_encoding::DecodeConsole(line, consoleEncoding_, false).text);
	if (!partial.empty())
	{
		const auto decoded = text_encoding::DecodeConsole(partial, consoleEncoding_, true);
		if (!decoded.text.empty()) AddLine(decoded.text);
		// 途中行は pending_ に残したままにする。未完成の末尾バイトは
		// 次回の Pump で続きのバイトと結合され、行全体が再デコードされる。
		partialLineShown_ = !decoded.text.empty();
	}

	if (failed) AddLine("コマンドの出力を読み取れません: " + error, LineKind::Error);
	if (finished && !failed && exitCode != 0 && !hadOutput)
		AddLine("コマンドが失敗しました (終了コード " + std::to_string(exitCode) + ")", LineKind::Error);
	if (finished)
	{
		// 実行が終われば未完了行はもう置き換わらない。確定行として残す。
		partialLineShown_ = false;
		process_.reset();
	}
}

void CommandPrompt::SubmitInput()
{
	if (!process_ || !process_->AcceptsInput()) return;

	// 入力より前に届いている出力を先に表示し、順序を保つ。
	CollectOutput(std::max<std::size_t>(1, config::Current().outputLineLimit));
	if (!process_) return;

	const auto &input = input_.Text();
	if (partialLineShown_)
	{
		// 端末と同じように、改行待ちの行 (プロンプトなど) の続きへ
		// 入力を表示する。プロセス側の途中行は確定扱いにして、
		// 後から同じ内容が二重に表示されないようにする。
		if (!lines_.empty())
		{
			lines_.back().text += input;
			scrollToBottom_ = true;
		}
		else
		{
			AddLine(input, LineKind::Command);
		}
		process_->TakePartial();
		partialLineShown_ = false;
	}
	else
	{
		AddLine(input, LineKind::Command);
	}
	process_->Write(text_encoding::EncodeConsole(input + platform::LineEnding(), consoleEncoding_));
	input_.Clear();
}

CommandPrompt::EventResult CommandPrompt::Execute(std::string_view rawLine)
{
	EventResult result;
	const auto line = Trim(rawLine);
	if (line.empty()) return result;
	// Trim は " \t\r\n" しか除去しないが、Tokenize は isspace 全体を区切りとして扱う。
	// そのため "\v" や "\f" だけの行では Trim 後も非空のままトークンが 0 個になる。
	const auto tokens = Tokenize(line);
	if (tokens.empty()) return result;
	// 実行中は次のコマンドを受け付けない。出力の回収は Pump() が行う。
	if (IsRunning()) return result;
	result.handled = true;

	AddLine(PromptText() + std::string(line), LineKind::Command);
	const auto commandText = std::string(line);
	if (history_.empty() || history_.back() != commandText) history_.push_back(commandText);
	historyIndex_ = history_.size();
	draft_.clear();

	const auto command = AsciiLower(tokens.front());

	if (command == "help" || command == "?")
	{
		AddLine("組み込みコマンド:", LineKind::Info);
		AddLine("  help                  このヘルプを表示", LineKind::Info);
		AddLine("  pwd                   現在のディレクトリを表示", LineKind::Info);
		AddLine("  cd <path>             このタブのカレントディレクトリを移動", LineKind::Info);
		AddLine("  ls [path]             一覧を表示 (dir も可)", LineKind::Info);
		AddLine("  open <path>           新しいタブで開く (既定: active)", LineKind::Info);
		AddLine("  open -p <l|r|b|1|2|3> <path>", LineKind::Info);
		AddLine("                        指定パネルで新しいタブを開く", LineKind::Info);
		AddLine("  edit [--encoding <enc>] [-p <l|r|b|1|2|3>] <path>", LineKind::Info);
		AddLine("                        エディタで開く (既定は UTF-8)", LineKind::Info);
		AddLine("  tab [-p panel] [path] 新しいプロンプトタブを開く", LineKind::Info);
		AddLine("                        既定は同じパネル・現在のディレクトリ", LineKind::Info);
		AddLine("  echo <text>           テキストを表示", LineKind::Info);
		AddLine("  clear                 出力を消去 (cls も可)", LineKind::Info);
		AddLine("  settings              設定ファイルを開く", LineKind::Info);
		AddLine("  settings load         設定ファイルを再読み込み", LineKind::Info);
		AddLine("  exit                  このコマンドプロンプトタブを閉じる", LineKind::Info);
		AddLine("  上記以外              外部コマンドとして実行", LineKind::Info);
		return result;
	}
	if (command == "clear" || command == "cls")
	{
		Clear();
		return result;
	}
	if (command == "pwd")
	{
		AddLine(ToUtf8(cwd_));
		return result;
	}
	if (command == "cd")
	{
		const auto target = tokens.size() > 1 ? Resolve(tokens[1]) : Home();
		std::error_code ec;
		if (!fs::is_directory(target, ec))
		{
			AddLine("cd: ディレクトリがありません: " + (tokens.size() > 1 ? tokens[1] : "~"), LineKind::Error);
			return result;
		}
		cwd_ = target;
		return result;
	}
	if (command == "ls" || command == "dir")
	{
		const auto target = tokens.size() > 1 ? Resolve(tokens[1]) : cwd_;
		std::error_code ec;
		fs::directory_iterator it(target, ec);
		if (ec)
		{
			AddLine("ls: " + ec.message(), LineKind::Error);
			return result;
		}

		struct Row
		{
			std::string name;
			bool directory;
			std::string size;
		};
		std::vector<Row> rows;
		for (; it != fs::directory_iterator{}; it.increment(ec))
		{
			if (ec) break;
			const auto name = ToUtf8(it->path().filename());
			if (name.empty()) continue;
			const bool directory = it->is_directory(ec);
			ec.clear();
			std::string size = "<DIR>";
			if (!directory)
			{
				const auto bytes = it->file_size(ec);
				size = ec ? std::string("-") : FormatSize(bytes);
				ec.clear();
			}
			rows.push_back({name, directory, std::move(size)});
		}
		std::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) {
			if (a.directory != b.directory) return a.directory;
			return LessNameNatural(a.name, b.name);
		});
		for (const auto &row : rows)
			AddLine(row.directory ? "  [DIR]  " + row.name : "         " + row.name + "  " + row.size);
		AddLine(std::to_string(rows.size()) + " 件", LineKind::Info);
		return result;
	}
	if (command == "open")
	{
		constexpr auto usage = "使い方: open [-p l|r|b|1|2|3] <path>";
		std::string panelTarget = "active";
		ArgumentCursor args(tokens);
		if (args.AcceptOption({"-p", "--panel"}))
		{
			if (args.Empty())
			{
				AddLine(std::string(usage), LineKind::Error);
				return result;
			}
			panelTarget = AsciiLower(args.Take());
		}
		if (args.Remaining() != 1)
		{
			AddLine(std::string(usage), LineKind::Error);
			return result;
		}
		if (!IsValidPanelTarget(panelTarget, false))
		{
			AddLine("open: パネル指定が不正です: " + panelTarget + " (l|r|b|1|2|3)", LineKind::Error);
			return result;
		}
		const auto &pathText = args.Take();
		const auto target = Resolve(pathText);
		std::error_code ec;
		if (!fs::exists(target, ec))
		{
			AddLine("open: 見つかりません: " + pathText, LineKind::Error);
			return result;
		}
		result.request = Request::OpenPath;
		result.panelTarget = panelTarget;
		result.path = target;
		return result;
	}
	if (command == "edit")
	{
		constexpr auto usage = "使い方: edit [--encoding <utf8|cp932|932>] [-p l|r|b|1|2|3] <path>";
		std::string panelTarget = "active";
		TextEncoding encoding = config::Current().textEncoding;
		ArgumentCursor args(tokens);
		while (!args.Empty())
		{
			if (args.AcceptOption({"-p", "--panel"}))
			{
				if (args.Empty())
				{
					AddLine(std::string(usage), LineKind::Error);
					return result;
				}
				panelTarget = AsciiLower(args.Take());
				continue;
			}
			if (args.AcceptOption({"--encoding", "-e"}))
			{
				if (args.Empty())
				{
					AddLine(std::string(usage), LineKind::Error);
					return result;
				}
				const auto &value = args.Take();
				TextEncoding parsed;
				if (!ParseTextEncoding(value, parsed))
				{
					AddLine("edit: 文字コードが不正です: " + value + " (例: utf8, cp932, 932)", LineKind::Error);
					return result;
				}
				encoding = parsed;
				continue;
			}
			if (args.AcceptOption({"--cp932", "-cp932"}))
			{
				encoding = {932};
				continue;
			}
			break;
		}
		if (args.Remaining() != 1)
		{
			AddLine(std::string(usage), LineKind::Error);
			return result;
		}
		if (!IsValidPanelTarget(panelTarget, false))
		{
			AddLine("edit: パネル指定が不正です: " + panelTarget + " (l|r|b|1|2|3)", LineKind::Error);
			return result;
		}
		const auto &pathText = args.Take();
		const auto target = Resolve(pathText);
		std::error_code ec;
		const bool exists = fs::exists(target, ec);
		if (ec)
		{
			AddLine("edit: パスを確認できません: " + pathText, LineKind::Error);
			return result;
		}
		if (exists)
		{
			std::error_code dirEc;
			if (fs::is_directory(target, dirEc))
			{
				AddLine("edit: ディレクトリは開けません: " + pathText, LineKind::Error);
				return result;
			}
		}
		else
		{
			const auto parent = target.parent_path();
			std::error_code parentEc;
			const bool parentOk =
				parent.empty() || (fs::exists(parent, parentEc) && fs::is_directory(parent, parentEc));
			if (parentEc || !parentOk)
			{
				AddLine("edit: 親ディレクトリが見つかりません: " + pathText, LineKind::Error);
				return result;
			}
		}
		result.request = Request::EditPath;
		result.panelTarget = panelTarget;
		result.path = target;
		result.encoding = encoding;
		return result;
	}
	if (command == "settings")
	{
		if (tokens.size() == 1) result.request = Request::OpenSettings;
		else if (tokens.size() == 2 && AsciiLower(tokens[1]) == "load") result.request = Request::LoadSettings;
		else
		{
			AddLine("使い方: settings [load]", LineKind::Error);
			return result;
		}
		return result;
	}
	if (command == "tab")
	{
		constexpr auto usage = "使い方: tab [-p l|r|b|1|2|3] [path]";
		std::string panelTarget = "current";
		ArgumentCursor args(tokens);
		if (args.AcceptOption({"-p", "--panel"}))
		{
			if (args.Empty())
			{
				AddLine(std::string(usage), LineKind::Error);
				return result;
			}
			panelTarget = AsciiLower(args.Take());
		}
		if (!IsValidPanelTarget(panelTarget, true))
		{
			AddLine("tab: パネル指定が不正です: " + panelTarget + " (l|r|b|1|2|3)", LineKind::Error);
			return result;
		}
		if (args.Remaining() > 1)
		{
			AddLine(std::string(usage), LineKind::Error);
			return result;
		}
		fs::path directory = cwd_;
		std::string display = ToUtf8(cwd_);
		if (!args.Empty())
		{
			const auto &argument = args.Take();
			directory = Resolve(argument);
			display = argument;
		}
		std::error_code ec;
		if (!fs::is_directory(directory, ec))
		{
			AddLine("tab: ディレクトリがありません: " + display, LineKind::Error);
			return result;
		}
		result.request = Request::NewPromptTab;
		result.path = directory;
		result.panelTarget = panelTarget;
		return result;
	}
	if (command == "echo")
	{
		const auto pos = line.find_first_of(" \t");
		AddLine(pos == std::string_view::npos ? std::string{} : StripQuotes(Trim(line.substr(pos))));
		return result;
	}
	if (command == "exit" || command == "quit")
	{
		result.request = Request::CloseTab;
		return result;
	}

	RunExternal(commandText);
	return result;
}

void CommandPrompt::InsertText(const char *text)
{
	if (!text) return;
	input_.Insert(text);
}

void CommandPrompt::RecallHistory(int delta)
{
	if (history_.empty()) return;
	if (delta < 0)
	{
		if (historyIndex_ == history_.size()) draft_ = input_.Text();
		if (historyIndex_ > 0) --historyIndex_;
	}
	else if (historyIndex_ < history_.size()) { ++historyIndex_; }
	input_.SetText(historyIndex_ < history_.size() ? history_[historyIndex_] : draft_, true);
}

void CommandPrompt::MoveCaretToPoint(const SDL3::Point &point, const SDL3::Rect &area, SDL3::TTF::Font *font)
{
	const int lineHeight = LineHeight(font);
	const int padding = config::Current().padding;
	const int inputY = area.rect.y + area.rect.h - lineHeight - padding;
	if (point.point.y < inputY) return;

	const int promptWidth = TextWidth(font, PromptText());
	const int textX = area.rect.x + padding + promptWidth;
	const int localX = point.point.x - textX;
	const int available = std::max(0, area.rect.x + area.rect.w - padding - textX);
	input_.HandleClickLocalX(localX, font, available, 0);
}

void CommandPrompt::CompleteFilename()
{
	const auto caret = input_.Caret();
	if (caret == 0) return;

	std::size_t argumentStart = 0;
	for (std::size_t i = 0; i < caret; ++i)
	{
		const auto c = static_cast<unsigned char>(input_.Text()[i]);
		if (std::isspace(c)) argumentStart = i + 1;
	}
	if (argumentStart == 0)
	{
		// コマンド名の補完は行わない。
		if (argumentStart >= caret) return;
	}
	if (argumentStart >= caret) return;

	const bool quoted = input_.Text()[argumentStart] == '"' || input_.Text()[argumentStart] == '\'';
	const std::size_t replacementStart = argumentStart;
	std::string partial = input_.Text().substr(argumentStart, caret - argumentStart);
	if (quoted) { partial.erase(0, 1); }
	else
	{
		const std::size_t closing = partial.find_first_of("\"'");
		if (closing != std::string::npos) partial.erase(closing);
	}

	std::string directoryText;
	std::string filePrefix = partial;
	const auto separator = partial.find_last_of("/\\");
	if (separator != std::string::npos)
	{
		directoryText = partial.substr(0, separator + 1);
		filePrefix = partial.substr(separator + 1);
	}

	fs::path directory;
	if (directoryText.empty()) { directory = cwd_; }
	else
	{
		directory = Resolve(directoryText);
	}

	std::vector<std::string> matches;
	std::error_code ec;
	for (fs::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec))
	{
		if (ec) break;
		const auto name = ToUtf8(it->path().filename());
		if (name.empty()) continue;
		bool match = filePrefix.size() <= name.size();
		for (std::size_t i = 0; match && i < filePrefix.size(); ++i)
		{
			match = LowerAscii(static_cast<unsigned char>(filePrefix[i])) ==
					LowerAscii(static_cast<unsigned char>(name[i]));
		}
		if (match) matches.push_back(name);
	}
	if (matches.empty()) return;

	std::sort(matches.begin(), matches.end(), LessNameNatural);
	std::string common = matches.front();
	for (const auto &name : matches)
	{
		std::size_t i = 0;
		while (i < common.size() && i < name.size() &&
			   LowerAscii(static_cast<unsigned char>(common[i])) == LowerAscii(static_cast<unsigned char>(name[i])))
			++i;
		common.erase(i);
	}

	std::string completed = directoryText + common;
	if (matches.size() == 1)
	{
		std::error_code typeError;
		const auto candidate = directory / FromUtf8(common);
		if (fs::is_directory(candidate, typeError)) completed += static_cast<char>(fs::path::preferred_separator);
	}

	std::string replacement = completed;
	if (quoted || replacement.find_first_of(" \t\"'") != std::string::npos)
	{
		std::string quotedReplacement = "\"";
		for (const char c : replacement)
		{
			if (c == '"') quotedReplacement += '\\';
			quotedReplacement += c;
		}
		quotedReplacement += '"';
		replacement = std::move(quotedReplacement);
	}

	input_.Replace(replacementStart, caret, replacement);
	draft_.clear();
}

void CommandPrompt::UpdateLayout(const SDL3::Rect &area, SDL3::TTF::Font *font)
{
	if (area.rect.w <= 0 || area.rect.h <= 0) return;
	const int lineHeight = LineHeight(font);
	const int padding = config::Current().padding;
	const int outputTop = area.rect.y + padding;
	const int inputY = area.rect.y + area.rect.h - lineHeight - padding;
	const auto rows = ui::CountRows(inputY - outputTop, lineHeight);

	if (scrollToBottom_)
	{
		scroll_ = ui::MaxScroll(lines_.size(), rows);
		scrollToBottom_ = false;
	}
	else if (rows != visibleRows_)
	{
		// パネルの高さが変わったときは、表示領域の下端の行を維持する。
		// 最下部にいるときはそのまま最下部に追従する。
		scroll_ = ui::Shift(scroll_, ui::ToDelta(visibleRows_) - ui::ToDelta(rows), lines_.size());
	}
	visibleRows_ = rows;
	scroll_ = ui::ClampScroll(scroll_, lines_.size(), rows);

	const int promptWidth = TextWidth(font, PromptText());
	const int textX = area.rect.x + padding + promptWidth;
	const int available = std::max(0, area.rect.w - (textX - area.rect.x) - padding - caretWidth);
	input_.EnsureCaretVisible(font, available, 0);
}

CommandPrompt::CommandPrompt() : CommandPrompt(fs::path{}) {}

CommandPrompt::CommandPrompt(const fs::path &directory)
{
	consoleEncoding_ = config::Current().textEncoding;
	std::error_code ec;
	if (!directory.empty())
	{
		const auto absolute = fs::absolute(directory, ec);
		cwd_ = ec ? directory.lexically_normal() : absolute.lexically_normal();
	}
	else
	{
		cwd_ = fs::current_path(ec);
		if (ec) cwd_ = fs::path("/");
	}
	AddLine("Prefix Explorer コマンドプロンプト ('help' でコマンド一覧)", LineKind::Info);
}

void CommandPrompt::InsertPaths(const std::vector<fs::path> &paths)
{
	if (paths.empty()) return;
	std::string text;
	for (const auto &path : paths)
	{
		if (!text.empty()) text += ' ';
		text += QuotedPath(path);
	}
	const auto &cur = input_.Text();
	const auto caret = input_.Caret();
	if (!cur.empty() && caret > 0 && !std::isspace(static_cast<unsigned char>(cur[caret - 1]))) text.insert(0, " ");
	InsertText(text.c_str());
}

void CommandPrompt::RunBatchFile(const fs::path &path)
{
	if (!path.parent_path().empty()) cwd_ = path.parent_path();
	const auto command = "\"" + ToUtf8(path.filename()) + "\"";
	AddLine(PromptText() + command, LineKind::Command);
	RunExternal(command);
}

void CommandPrompt::Clear()
{
	lines_.clear();
	partialLineShown_ = false;
	scroll_ = 0;
	scrollToBottom_ = true;
}

bool CommandPrompt::PerformAction(Action action)
{
	switch (action)
	{
	case Action::ClearOutput: Clear(); return true;
	case Action::ClearInput: input_.Clear(); return true;
	case Action::CloseStandardInput:
		if (!process_) return false;
		process_->CloseInput();
		return true;
	default: return false;
	}
}

void CommandPrompt::Draw(SDL3::Renderer &renderer, SDL3::Rect area, SDL3::TTF::Font *textFont,
						 TextRenderer &textRenderer, bool focused)
{
	if (area.rect.w <= 0 || area.rect.h <= 0) return;
	auto clip = renderer.EnterClip(area);

	renderer.SetDrawColor(Theme::BackGround);
	renderer.FillRect(area);
	renderer.SetDrawColor(Theme::DisabledText);
	const float lineY = ui::ToFloat(area.rect.y) + ui::halfPixel;
	renderer.Line({ui::ToFloat(area.rect.x), lineY}, {ui::ToFloat(area.rect.x + area.rect.w), lineY});

	const int lineHeight = LineHeight(textFont);
	const int padding = config::Current().padding;
	const int outputTop = area.rect.y + padding;
	const int inputY = area.rect.y + area.rect.h - lineHeight - padding;

	const auto rows = ui::CountRows(inputY - outputTop, lineHeight);

	const auto last = std::min(lines_.size(), scroll_ + rows);
	for (auto i = scroll_; i < last; ++i)
	{
		const auto &line = lines_[i];
		const SDL3::Color &color = line.kind == LineKind::Error     ? SDL3::Color::Red
								   : line.kind == LineKind::Info    ? Theme::DisabledText
								   : line.kind == LineKind::Command ? Theme::FocusedText
																	: Theme::Text;
		textRenderer.Draw(renderer, textFont, line.text,
						  {area.rect.x + padding, outputTop + ui::ToDelta(i - scroll_) * lineHeight + textInsetY},
						  color);
	}

	renderer.SetDrawColor(focused ? Theme::FocusedTextBackGround : Theme::BackGround);
	renderer.FillRect(SDL3::Rect{area.rect.x, inputY - inputFrameInset, area.rect.w, lineHeight + inputFrameExtra});

	const auto prompt = PromptText();
	const int promptWidth = TextWidth(textFont, prompt);
	const int textX = area.rect.x + padding + promptWidth;

	textRenderer.Draw(renderer, textFont, prompt, {area.rect.x + padding, inputY + textInsetY},
					  focused ? Theme::FocusedText : Theme::DisabledText);
	// ScrollX is pixel-based; draw by shifting text origin.
	const int textOriginX = textX - ui::ToDelta(input_.ScrollX());
	textRenderer.Draw(renderer, textFont, input_.Text(), {textOriginX, inputY + textInsetY}, Theme::Text);
	if (focused)
	{
		const int caretX = input_.CaretX(textFont);
		renderer.SetDrawColor(Theme::FocusedText);
		renderer.FillRect(SDL3::Rect{textX + caretX, inputY + textInsetY, caretWidth,
									 std::max(minHighlightHeight, lineHeight - caretHeightReduction)});
	}

	ScrollBar::Draw(renderer, VScrollLayout(area, textFont), draggingScroll_);
}

SDL3::Rect CommandPrompt::OutputArea(const SDL3::Rect &area, SDL3::TTF::Font *font) const
{
	const int lineHeight = LineHeight(font);
	const int padding = config::Current().padding;
	const int outputTop = area.rect.y + padding;
	const int inputY = area.rect.y + area.rect.h - lineHeight - padding;
	return {area.rect.x, outputTop, area.rect.w, std::max(0, inputY - outputTop)};
}

ScrollBar::Layout CommandPrompt::VScrollLayout(const SDL3::Rect &area, SDL3::TTF::Font *font) const
{
	const auto rows = ui::CountRows(OutputArea(area, font).rect.h, LineHeight(font));
	return ScrollBar::Vertical(OutputArea(area, font), lines_.size(), rows, scroll_);
}

bool CommandPrompt::HandleScrollBarEvent(const SDL_Event &event, const SDL3::Rect &area, SDL3::TTF::Font *font,
										 EventResult &result)
{
	const auto layout = VScrollLayout(area, font);
	switch (event.type)
	{
	case SDL_EVENT_MOUSE_BUTTON_DOWN: {
		if (event.button.button != SDL_BUTTON_LEFT) return false;
		const auto point = ui::ToPoint(event.button.x, event.button.y);
		if (!layout.visible || !layout.track.PointInRect(point)) return false;
		draggingScroll_ = true;
		if (const auto scroll = ScrollBar::ScrollFromClickY(layout, point.point.y)) scroll_ = *scroll;
		result.handled = true;
		return true;
	}
	case SDL_EVENT_MOUSE_MOTION:
		if (!draggingScroll_) return false;
		if (const auto scroll = ScrollBar::ScrollFromClickY(layout, ui::ToPixel(event.motion.y))) scroll_ = *scroll;
		result.handled = true;
		return true;
	case SDL_EVENT_MOUSE_BUTTON_UP:
		if (!draggingScroll_ || event.button.button != SDL_BUTTON_LEFT) return false;
		draggingScroll_ = false;
		result.handled = true;
		return true;
	default: return false;
	}
}

std::optional<std::string> CommandPrompt::OutputLineAt(const SDL3::Point &point, const SDL3::Rect &area,
													   SDL3::TTF::Font *textFont) const
{
	const auto output = OutputArea(area, textFont);
	const int lineHeight = LineHeight(textFont);
	if (!output.PointInRect(point) || lineHeight <= 0) return std::nullopt;
	const auto row = ui::ToCount((point.point.y - output.rect.y) / lineHeight);
	if (row >= ui::CountRows(output.rect.h, lineHeight)) return std::nullopt;
	const auto index = scroll_ + row;
	if (index >= lines_.size()) return std::nullopt;
	return lines_[index].text;
}

CommandPrompt::EventResult CommandPrompt::HandleEventWithResult(const SDL_Event &event, const SDL3::Rect &area,
																SDL3::TTF::Font *textFont)
{
	EventResult result;
	if (HandleScrollBarEvent(event, area, textFont, result)) return result;
	const bool running = IsRunning();
	switch (event.type)
	{
	case SDL_EVENT_TEXT_INPUT:
		// 実行中は標準入力への入力として受け付ける。
		if (running && (!process_ || !process_->AcceptsInput())) return result;
		{
			const auto edit = input_.HandleEvent(event);
			result.handled = edit.handled;
		}
		return result;
	case SDL_EVENT_KEY_DOWN: {
		if (running)
		{
			// 実行中は入力行を標準入力の1行として扱う。
			// スクロールと消去もここで許可する。
			const bool acceptsInput = !process_ || process_->AcceptsInput();
			switch (event.key.key)
			{
			case SDLK_RETURN:
			case SDLK_KP_ENTER:
				SubmitInput();
				result.handled = true;
				return result;
			case SDLK_ESCAPE:
				input_.Clear();
				result.handled = true;
				return result;
			case SDLK_PAGEUP:
				ScrollOutput(-ui::ToDelta(PageRows(area, textFont)));
				result.handled = true;
				return result;
			case SDLK_PAGEDOWN:
				ScrollOutput(ui::ToDelta(PageRows(area, textFont)));
				result.handled = true;
				return result;
			default: break;
			}
			if (!acceptsInput)
			{
				// 標準入力を受け付けない実行中ジョブでは貼り付けのみ抑止する。
				// ローカル入力バッファの編集/移動は従来どおり許可する。
				if ((event.key.mod & SDL_KMOD_CTRL) != 0 && event.key.key == SDLK_V)
				{
					result.handled = true;
					return result;
				}
			}
			const auto edit = input_.HandleEvent(event);
			result.handled = edit.handled;
			return result;
		}
		switch (event.key.key)
		{
		case SDLK_RETURN:
		case SDLK_KP_ENTER:
			result = Execute(input_.Text());
			input_.Clear();
			draft_.clear();
			historyIndex_ = history_.size();
			return result;
		case SDLK_UP:
			RecallHistory(-1);
			result.handled = true;
			return result;
		case SDLK_DOWN:
			RecallHistory(1);
			result.handled = true;
			return result;
		case SDLK_TAB:
			CompleteFilename();
			result.handled = true;
			return result;
		case SDLK_PAGEUP:
			ScrollOutput(-ui::ToDelta(PageRows(area, textFont)));
			result.handled = true;
			return result;
		case SDLK_PAGEDOWN:
			ScrollOutput(ui::ToDelta(PageRows(area, textFont)));
			result.handled = true;
			return result;
		case SDLK_ESCAPE:
			input_.Clear();
			result.handled = true;
			return result;
		default: break;
		}
		const auto edit = input_.HandleEvent(event);
		result.handled = edit.handled;
		return result;
	}
	case SDL_EVENT_MOUSE_WHEEL:
		if (!area.PointInRect(ui::ToPoint(event.wheel.mouse_x, event.wheel.mouse_y))) return result;
		ScrollOutput(ui::WheelDelta(event));
		result.handled = true;
		return result;
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
		if (event.button.button != SDL_BUTTON_LEFT || !area.PointInRect(ui::ToPoint(event.button.x, event.button.y)))
			return result;
		MoveCaretToPoint(ui::ToPoint(event.button.x, event.button.y), area, textFont);
		result.handled = true;
		return result;
	default: return result;
	}
}
