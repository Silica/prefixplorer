#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "SDL3-wrapper/SDL3.h"
#include "SDL3-wrapper/SDL3_ttf.h"

#include "single_line_input.h"
#include "text_renderer.h"
#include "ui_types.h"

// 汎用モーダルダイアログ。表示中は他のUIへの入力を渡さない。
// ファイル未保存確認、進捗表示、通知など用途ごとに内容を差し替えて使う。
// input を有効にすると単一行テキスト入力も扱える（新規作成名・リネーム用）。
class Dialog
{
  public:
	enum class ButtonKind
	{
		Normal,
		Default, // Enter で実行
		Cancel,  // Esc で実行（無ければ閉じるだけ）
	};

	struct Button
	{
		std::string label;
		std::function<void()> action;
		ButtonKind kind = ButtonKind::Normal;
		bool enabled = true;

		static Button Make(std::string label, std::function<void()> action, ButtonKind kind = ButtonKind::Normal,
						   bool enabled = true)
		{ return {std::move(label), std::move(action), kind, enabled}; }
	};

	struct Progress
	{
		bool visible = false;
		bool indeterminate = false;
		float value = 0.0f; // 0.0 - 1.0
		std::string label;
	};

  private:
	static constexpr int dialogMinWidth = 320;
	static constexpr int dialogMaxWidth = 560;
	static constexpr int dialogMargin = 24;
	static constexpr int titlePaddingY = 10;
	static constexpr int bodyPaddingX = 16;
	static constexpr int bodyPaddingY = 12;
	static constexpr int buttonAreaPadding = 12;
	static constexpr int buttonGap = 8;
	static constexpr int buttonPaddingX = 18;
	static constexpr int buttonMinWidth = 72;
	static constexpr int lineGap = 4;
	static constexpr int progressHeight = 12;
	static constexpr int progressGap = 8;
	static constexpr int border = 1;
	static constexpr int inputPaddingX = 6;
	static constexpr int inputPaddingY = 4;
	static constexpr int inputGap = 8;

	bool open_ = false;
	std::string title_;
	std::vector<std::string> lines_;
	std::vector<Button> buttons_;
	Progress progress_;
	SDL3::Rect bounds_{0, 0, 0, 0};
	std::vector<SDL3::Rect> buttonBounds_;
	std::optional<ui::Index> hover_;
	std::optional<ui::Index> pressed_;
	std::optional<ui::Index> focused_;

	// 単一行入力。inputEnabled_ のときだけ表示・編集する。
	bool inputEnabled_ = false;
	SingleLineInput input_;
	SDL3::Rect inputBounds_{0, 0, 0, 0};

	// レイアウト再計算は内容・ビューポート・フォントが変わったときだけ行う。
	bool layoutDirty_ = true;
	SDL3::Rect layoutViewport_{0, 0, 0, 0};
	SDL3::TTF::Font *layoutFont_ = nullptr;
	// ビューポートに収まらないメッセージは、この範囲だけを描画してスクロールする。
	ui::Index firstVisibleLine_ = 0;
	ui::Count visibleLineCount_ = 0;

	static std::vector<std::string> SplitLines(std::string_view text);
	int LineHeight(SDL3::TTF::Font *font) const;

	std::optional<ui::Index> DefaultButton() const;
	std::optional<ui::Index> CancelButton() const;
	std::optional<ui::Index> NextEnabled(std::optional<ui::Index> from, int direction) const;
	std::optional<ui::Index> ButtonAt(const SDL3::Point &point) const;

	void Activate(std::optional<ui::Index> index);
	void Layout(const SDL3::Rect &viewport, SDL3::TTF::Font *font);
	void ScrollLines(ui::Delta delta);
	void EnsureCaretVisible(SDL3::TTF::Font *font);
	void MoveCaretToInputPoint(const SDL3::Point &point, SDL3::TTF::Font *font);

  public:
	bool IsOpen() const { return open_; }
	bool WantsTextInput() const { return open_ && inputEnabled_; }
	const std::string &InputText() const { return input_.Text(); }

	void Close();

	void Open(std::string title, std::string message, std::vector<Button> buttons, const SDL3::Rect &viewport,
			  SDL3::TTF::Font *font, Progress progress);
	void Open(std::string title, std::string message, std::vector<Button> buttons, const SDL3::Rect &viewport,
			  SDL3::TTF::Font *font);

	// 単一行入力付きダイアログ。ボタンの action から InputText() で値を取得できる。
	void OpenInput(std::string title, std::string message, std::string initialValue, std::vector<Button> buttons,
				   const SDL3::Rect &viewport, SDL3::TTF::Font *font);

	void SetMessage(std::string message, const SDL3::Rect &viewport, SDL3::TTF::Font *font);

	void SetProgress(float value, std::string label = {}, bool visible = true);
	void SetIndeterminateProgress(std::string label = {}, bool visible = true);

	void SetButtons(std::vector<Button> buttons, const SDL3::Rect &viewport, SDL3::TTF::Font *font);

	// モーダル: 開いている間は常にイベントを消費する。
	bool HandleEvent(const SDL_Event &event);

	void Draw(SDL3::Renderer &renderer, SDL3::TTF::Font *font, TextRenderer &textRenderer, const SDL3::Rect &viewport);
};
