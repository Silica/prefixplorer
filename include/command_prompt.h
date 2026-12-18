#pragma once

#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "SDL3-wrapper/SDL3.h"
#include "SDL3-wrapper/SDL3_ttf.h"

#include "action.h"
#include "path_util.h"
#include "process_job.h"
#include "scrollbar.h"
#include "single_line_input.h"
#include "text_encoding.h"
#include "text_renderer.h"
#include "ui_types.h"

// 下部パネルに置く簡易コマンドプロンプト。
// 組み込みコマンドに加えて、未知のコマンドは外部コマンドとして実行する。
class CommandPrompt
{
  public:
	// 内容側から App へ返す要求。グローバルの Action とは別物。
	enum class Request
	{
		None,
		OpenPath,
		EditPath,
		OpenSettings,
		LoadSettings,
		NewPromptTab,
		CloseTab,
	};

	struct EventResult
	{
		bool handled = false;
		Request request = Request::None;
		std::filesystem::path path;
		// EditPath の読み書きに使う文字コード。
		TextEncoding encoding = TextEncoding::Utf8();
		// OpenPath / EditPath / NewPromptTab 用。NewPromptTab は "current" で呼び出し元パネル。
		std::string panelTarget = "active";
	};

  private:
	static constexpr int pageReserveHeight = 40;
	static constexpr int inputFrameInset = 2;
	static constexpr int inputFrameExtra = 4;
	static constexpr int textInsetY = 1;
	static constexpr int caretWidth = 2;
	static constexpr int minHighlightHeight = 2;
	static constexpr int caretHeightReduction = 4;

	enum class LineKind
	{
		Normal,
		Command,
		Info,
		Error,
	};

	struct Line
	{
		std::string text;
		LineKind kind = LineKind::Normal;
	};

	// 出力行のリングバッファ。上限に達したら最古の行を再利用し、追記を O(1) にする。
	class LineBuffer
	{
	  public:
		std::size_t size() const { return size_; }
		bool empty() const { return size_ == 0; }
		void clear();
		void push_back(Line line, std::size_t limit);
		void pop_back();
		Line &back();
		const Line &back() const;
		Line &operator[](std::size_t index);
		const Line &operator[](std::size_t index) const;

	  private:
		std::size_t PhysicalIndex(std::size_t logicalIndex) const;
		void DropFront(std::size_t count);
		void Grow(std::size_t limit);

		std::vector<Line> storage_;
		std::size_t first_ = 0;
		std::size_t size_ = 0;
	};

	std::filesystem::path cwd_;
	LineBuffer lines_;
	SingleLineInput input_;
	std::vector<std::string> history_;
	ui::Index historyIndex_ = 0;
	std::string draft_;
	ui::Index scroll_ = 0;
	ui::Count visibleRows_ = 0;
	bool scrollToBottom_ = true;
	bool partialLineShown_ = false;
	bool draggingScroll_ = false;

	// 外部コマンドはワーカースレッドを持たず、毎フレームの Pump() で
	// ノンブロッキングに出力を回収する。前景ジョブはこのプロンプトタブが所有する。
	std::shared_ptr<ProcessJob> process_;
	// 実行中の外部コマンドの標準入出力に使う文字コード。開始時に固定する。
	TextEncoding consoleEncoding_ = TextEncoding::Utf8();

	static std::string AsciiLower(std::string_view text);
	static std::string_view Trim(std::string_view text);
	static std::string StripQuotes(std::string_view text);
	static fs::path FromUtf8(std::string_view text);

	// 入力欄へ貼り付けるパス。空白を含む場合だけ二重引用符で囲む。
	static std::string QuotedPath(const fs::path &path);

	fs::path Home() const;
	fs::path Resolve(std::string_view argument) const;

	static std::vector<std::string> Tokenize(std::string_view line);
	static int LineHeight(SDL3::TTF::Font *font);
	static ui::Count PageRows(const SDL3::Rect &area, SDL3::TTF::Font *font);

	std::string PromptText() const;

	void AddLine(std::string text, LineKind kind = LineKind::Normal);
	void ScrollOutput(ui::Delta lines);

	SDL3::Rect OutputArea(const SDL3::Rect &area, SDL3::TTF::Font *font) const;
	ScrollBar::Layout VScrollLayout(const SDL3::Rect &area, SDL3::TTF::Font *font) const;
	bool HandleScrollBarEvent(const SDL_Event &event, const SDL3::Rect &area, SDL3::TTF::Font *font,
							  EventResult &result);

	// 外部コマンドを開始する。実行状態は Pump() が毎フレーム進める。
	// Background を指定した場合は出力を表示せず、タブを閉じても Kill しない。
	void RunExternal(const std::string &command, ProcessJob::Mode mode = ProcessJob::Mode::Foreground);

	// 実行中のコマンドから出力を回収し、画面へ反映する。
	// maxLines で 1 回に表示する行数を制限する。
	void CollectOutput(std::size_t maxLines = 512);

	// 実行中のコマンドの標準入力へ 1 行送る。
	void SubmitInput();

	EventResult Execute(std::string_view rawLine);

	void InsertText(const char *text);
	void RecallHistory(int delta);
	void MoveCaretToPoint(const SDL3::Point &point, const SDL3::Rect &area, SDL3::TTF::Font *font);
	void CompleteFilename();

  public:
	// 出力枠の行数と入力欄の見え方を更新する。
	// Draw はこの結果を読むだけにする。
	void UpdateLayout(const SDL3::Rect &area, SDL3::TTF::Font *font);

	CommandPrompt();
	// 指定パスを初期カレントディレクトリにする。空の場合はプロセスの
	// カレントディレクトリを使う。
	explicit CommandPrompt(const fs::path &directory);

	const fs::path &Directory() const { return cwd_; }
	const std::string &InputText() const { return input_.Text(); }

	// ドラッグ＆ドロップされたパスを、入力欄のカーソル位置へ空白区切りで貼り付ける。
	void InsertPaths(const std::vector<fs::path> &paths);
	void RunBatchFile(const fs::path &path);

	void Print(std::string text) { AddLine(std::move(text)); }
	void Clear();

	// 入力デバイスに依存しない操作。
	bool PerformAction(Action action);

	bool IsRunning() const { return process_ != nullptr; }
	bool AcceptsTextInput() const { return !IsRunning() || process_->AcceptsInput(); }

	// 実行中の外部コマンドから、そのフレームで読める分だけ出力を回収する。
	// 1 フレームあたりの行数を制限し、大量出力でも描画を止めない。
	void Pump() { CollectOutput(); }

	void Draw(SDL3::Renderer &renderer, SDL3::Rect area, SDL3::TTF::Font *textFont, TextRenderer &textRenderer,
			  bool focused);

	std::optional<std::string> OutputLineAt(const SDL3::Point &point, const SDL3::Rect &area,
											SDL3::TTF::Font *textFont) const;
	EventResult HandleEventWithResult(const SDL_Event &event, const SDL3::Rect &area, SDL3::TTF::Font *textFont);

	bool HandleEvent(const SDL_Event &event, const SDL3::Rect &area, SDL3::TTF::Font *font)
	{ return HandleEventWithResult(event, area, font).handled; }
};
