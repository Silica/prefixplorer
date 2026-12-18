#pragma once

#include <SDL3/SDL_events.h>

#include <cstddef>
#include <string>
#include <string_view>

#include "SDL3-wrapper/SDL3_ttf.h"

#include "text_renderer.h"
#include "ui_types.h"
#include "utf8.h"

// 単一行の UTF-8 テキスト入力状態。バッファ・キャレット・横スクロールを持ち、
// 挿入/削除/移動/当たり判定/キャレット可視化を共通化する。
// 改行・タブ・制御文字は単一行入力として受け付けない。
class SingleLineInput
{
  public:
	struct EditResult
	{
		bool handled = false;
		bool textChanged = false;
	};

  private:
	std::string text_;
	std::size_t caret_ = 0;
	// 描画時の横スクロール量（整数ピクセル）。
	ui::Index scrollX_ = 0;

	void ClampCaret();

  public:
	const std::string &Text() const { return text_; }
	std::size_t Caret() const { return caret_; }
	ui::Index ScrollX() const { return scrollX_; }
	void SetScrollX(ui::Index scrollX) { scrollX_ = scrollX; }

	bool Empty() const { return text_.empty(); }
	std::size_t Size() const { return text_.size(); }
	void Clear();

	// text を差し替える。caretToEnd が true なら末尾へ、false なら既存位置を維持して丸める。
	void SetText(std::string text, bool caretToEnd = true);

	// キャレット位置へ挿入する。改行/タブ/制御文字は除去する。
	bool Insert(std::string_view text);
	// 指定範囲を置換し、キャレットを挿入末尾へ置く。
	bool Replace(std::size_t begin, std::size_t end, std::string_view replacement);

	bool DeleteBackward();
	bool DeleteForward();
	void DeleteRange(std::size_t begin, std::size_t end);

	void MoveLeft();
	void MoveRight();
	void MoveHome();
	void MoveEnd();
	void SetCaret(std::size_t caret);

	// text の描画原点から見たローカルX（スクロール適用済み）に最も近い境界へ移動する。
	void MoveCaretToLocalX(int localX, SDL3::TTF::Font *font);

	// クリック位置(localX: text描画原点からのX、スクロール前)にキャレットを移動し可視化する。
	// 座標が入力欄内かどうかの判定は呼び出し側(親)が行う。
	void HandleClickLocalX(int localX, SDL3::TTF::Font *font, int available, int margin = 16);

	// キャレットが available 幅に収まるよう scrollX_ を調整する。
	void EnsureCaretVisible(SDL3::TTF::Font *font, int available, int margin = 24);

	// 現在の scrollX_ を考慮したキャレットのX座標（text 原点からのピクセル）。
	int CaretX(SDL3::TTF::Font *font) const;

	// クリップボード文字列をキャレット位置へ挿入する。空/無効なら false。
	bool PasteFromClipboard();

	// キー/テキスト入力イベントを共通処理する。
	// allowTabToConsume=false のとき Tab は handled=false を返し、呼び出し側の補完等へ回す。
	EditResult HandleEvent(const SDL_Event &event, bool allowTabToConsume = false);

	// 1行入力用に制御文字を除いた文字列を返す。
	static std::string FilterSingleLine(std::string_view text);
};
