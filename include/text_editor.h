#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "SDL3-wrapper/SDL3.h"
#include "SDL3-wrapper/SDL3_ttf.h"

#include "action.h"
#include "scrollbar.h"
#include "single_line_input.h"
#include "text_encoding.h"
#include "text_renderer.h"
#include "ui_types.h"

// 行単位のバッファを持つ簡易テキストエディタ。
// UTF-8 の文字境界、選択範囲、クリップボード、Undo/Redo、保存に対応する。
class TextEditor
{
	struct Position
	{
		std::size_t line = 0;
		std::size_t column = 0;

		bool operator==(const Position &) const = default;
	};

	// 編集1回あたりの状態。バッファ全体は保持せず、影響範囲の文字列だけを保持する。
	struct EditState
	{
		Position cursor;
		Position anchor;
		std::size_t desiredColumn = 0;
		std::string newline = "\n";
		std::uint64_t revision = 0;
	};

	struct TextDelta
	{
		Position start;
		std::string removed;
		std::string inserted;
		EditState before;
		EditState after;

		std::size_t ByteCost() const { return removed.size() + inserted.size(); }
	};

	struct Metrics
	{
		int lineHeight;
		int padding;
		int statusHeight;
		int findHeight;
		ui::Count rows;
		int textX;
	};

	static constexpr int caretMarginDivisor = 4;
	static constexpr int caretMarginMax = 24;
	static constexpr int minHighlightHeight = 2;
	static constexpr int caretWidth = 2;
	static constexpr int caretInsetY = 1;
	static constexpr int caretHeightReduction = 4;
	static constexpr int statusTextInsetY = 3;

	static std::size_t TabWidth();

	std::filesystem::path path_;
	std::vector<std::string> lines_{std::string{}};
	std::string newline_ = "\n";
	TextEncoding encoding_ = TextEncoding::Utf8();
	bool utf8Bom_ = false;
	bool needsEncodingConfirmation_ = false;
	Position cursor_;
	Position anchor_;
	std::size_t desiredColumn_ = 0;
	ui::Index scroll_ = 0;
	int horizontal_ = 0; // 表示領域左端からの横スクロール量（整数ピクセル）
	// 前回レイアウト時に画面内へ寄せたキャレット位置。ホイールやタッチの
	// スクロールではキャレットが動かないため、ここが変わったときだけ追従する。
	Position revealedCursor_;
	bool cursorRevealed_ = false;
	// 現在のバッファ状態と保存済み状態を表す通し番号。Undo/Redo で以前の
	// 状態へ戻っても保存時点かどうかを正しく判定できる。
	std::uint64_t currentRevision_ = 0;
	std::uint64_t savedRevision_ = 0;
	std::uint64_t nextRevision_ = 1;
	bool loaded_ = false; // Open() が成功して内容と path_ が揃っている間だけ true
	bool dragging_ = false;
	bool draggingVScroll_ = false;
	bool draggingHScroll_ = false;
	std::string error_;
	std::string warning_; // 読み込み時に変換した場合の警告（Undo/Redoでは消さない）
	// 検索バーは1行の部分一致だけを扱う。検索専用の索引などは持たない。
	bool finding_ = false;
	SingleLineInput findInput_;
	Position findOrigin_;
	bool findMissed_ = false;
	std::vector<TextDelta> undoStack_;
	std::vector<TextDelta> redoStack_;

	static bool IsWord(char c);

	// タブを空白で展開した表示用文字列と、元のバイト位置との対応を取る。
	static std::string DisplayLine(std::string_view line);
	static std::size_t DisplayOffset(std::string_view line, std::size_t byteOffset);
	static std::size_t SourceOffset(std::string_view line, std::size_t displayOffset);

	static bool Before(Position a, Position b) { return a.line < b.line || (a.line == b.line && a.column < b.column); }

	Position SelectionStart() const { return Before(cursor_, anchor_) ? cursor_ : anchor_; }
	Position SelectionEnd() const { return Before(cursor_, anchor_) ? anchor_ : cursor_; }
	bool HasSelection() const { return !(cursor_ == anchor_); }

	std::size_t ClampColumn(std::size_t line, std::size_t column) const;
	Position ClampPosition(Position p) const;
	std::string TextBetween(Position start, Position end) const;

	static std::vector<std::string> SplitLines(std::string_view text);
	static std::string NormalizeInput(std::string_view input);
	static Position EndAfter(Position start, std::string_view text);

	// [start, end) を replacement で置き換える。内部改行は '\n' のみ。
	void ApplyRange(Position start, Position end, std::string_view replacement);

	EditState CaptureState() const { return EditState{cursor_, anchor_, desiredColumn_, newline_, currentRevision_}; }
	void RestoreState(const EditState &state);

	void TrimHistory(std::vector<TextDelta> &history) const;
	void PushUndo(TextDelta delta);
	void CommitEdit(Position start, Position end, std::string_view replacement, Position cursorAfter,
					Position anchorAfter, std::size_t desiredAfter);

	// バッファを encoding_ で書き出す。replaceUnencodable が false で
	// 表現できない文字があれば、ファイルに触れず needsEncodingConfirmation_ を立てる。
	bool WriteContent(bool replaceUnencodable);

	Metrics GetMetrics(const SDL3::Rect &area, SDL3::TTF::Font *font) const;

	// キャレットが見える範囲に収まるよう、必要な分だけ横スクロールを動かす。
	void EnsureHorizontalVisible(int caretX, int available);
	void ScrollBy(ui::Delta delta, ui::Count rows);
	// 横スクロール量を delta ピクセル動かす。表示中の行より右へはスクロールしない。
	void ScrollHorizontalBy(ui::Delta delta, const Metrics &metrics, const SDL3::Rect &area, SDL3::TTF::Font *font);
	void SetColumn(std::size_t column, bool extend);
	void MoveHorizontal(int direction, bool extend);
	void MoveWord(int direction, bool extend);
	void MoveVertical(ui::Delta delta, bool extend);
	void SelectAll();
	void SelectWord(Position at);
	void SelectLine(std::size_t line);

	std::string SelectionText() const;

	// ASCII の大文字小文字だけを無視する。UTF-8 のバイト列は長さを変えずに素通しする。
	static std::string FoldCase(std::string_view text);

	// 行内だけを対象にした単純な部分一致検索。見つかった範囲を選択する。
	bool Find(bool forward, Position from);

	void SearchFromOrigin();
	void RepeatFind(bool forward);
	void CloseFind();

	// 検索バー表示中のキー入力を処理する。呼び出し側はエディタ側の操作へ渡さない。

	void DeleteCurrentSelection();
	void InsertText(std::string_view input);
	void DeleteBackward();
	void DeleteForward();
	void RemoveIndent();
	bool MoveCaretToPoint(const SDL3::Point &point, const SDL3::Rect &area, SDL3::TTF::Font *font, bool extend);

  public:
	// 選択中の1行を初期値にして検索バーを開く。
	void OpenFind();

	// 検索バー表示中は、文字入力・Enter・Esc などを検索側が占有する。
	bool IsFinding() const { return finding_; }

	// 入力デバイスに依存しない操作。キーイベントはここへ来る前に Action へ変換される。
	bool PerformAction(Action action);

	// 表示領域とフォントから行数を求め、スクロール位置を更新する。
	// Draw はこの結果を読むだけにする。
	void UpdateLayout(const SDL3::Rect &area, SDL3::TTF::Font *font);

	struct EventResult
	{ bool handled = false; };

	SDL3::Rect ContentArea(const SDL3::Rect &area, SDL3::TTF::Font *font) const;
	int MaxHorizontalScroll(const Metrics &metrics, const SDL3::Rect &area, SDL3::TTF::Font *font) const;
	ScrollBar::Layout VScrollLayout(const SDL3::Rect &area, SDL3::TTF::Font *font) const;
	ScrollBar::Layout HScrollLayout(const SDL3::Rect &area, SDL3::TTF::Font *font) const;
	bool HandleScrollBarEvent(const SDL_Event &event, const SDL3::Rect &area, SDL3::TTF::Font *font,
							  EventResult &result);

	// allowNew が true のとき、存在しないファイルは新規ファイルとして開く。
	// 親ディレクトリが存在しない場合は失敗する。
	bool Open(const std::filesystem::path &path, TextEncoding encoding = TextEncoding::Utf8(), bool allowNew = false);
	bool Save();
	// CP932 で表現できない文字を '?' にして保存する。バッファも '?' に揃える。
	bool SaveReplacingUnencodable();
	bool NeedsEncodingConfirmation() const { return needsEncodingConfirmation_; }

	const std::filesystem::path &Path() const { return path_; }
	TextEncoding Encoding() const { return encoding_; }
	bool Utf8Bom() const { return utf8Bom_; }
	bool IsLoaded() const { return loaded_; }
	bool IsModified() const { return currentRevision_ != savedRevision_; }
	bool CanUndo() const { return !undoStack_.empty(); }
	bool CanRedo() const { return !redoStack_.empty(); }
	const std::string &Error() const { return error_; }

	bool Undo();
	bool Redo();
	bool Copy();
	bool Cut();
	bool Paste();
	void SelectAllText() { SelectAll(); }

	void Draw(SDL3::Renderer &renderer, SDL3::Rect area, SDL3::TTF::Font *textFont, TextRenderer &textRenderer,
			  bool focused = true);

	EventResult HandleEvent(const SDL_Event &event, const SDL3::Rect &area, SDL3::TTF::Font *textFont);
};
