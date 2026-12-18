#pragma once

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "SDL3-wrapper/SDL3.h"
#include "SDL3-wrapper/SDL3_ttf.h"

#include "text_renderer.h"
#include "ui_types.h"

// ウインドウ内に自前描画する汎用ポップアップメニュー。
// 項目とコールバックだけを受け取り、ファイラー／タブ／その他どのUIからも開ける。
class ContextMenu
{
  public:
	struct Item
	{
		std::string label;
		std::function<void()> action;
		bool enabled = true;
		bool separator = false;

		static Item Entry(std::string label, std::function<void()> action, bool enabled = true)
		{ return Item{std::move(label), std::move(action), enabled, false}; }
		static Item Separator()
		{
			Item item;
			item.separator = true;
			return item;
		}
	};
	using Items = std::vector<Item>;

  private:
	static constexpr int border = 1;
	static constexpr int textPadding = 8;
	static constexpr int separatorHeight = 7;
	static constexpr int margin = 2;
	static constexpr int minWidth = 90;
	static constexpr int minSize = 40;
	static constexpr int lineInset = 6;
	static constexpr int hoverInset = 1;
	static constexpr int textInsetY = 1;

	bool open_ = false;
	SDL3::Rect bounds_{0, 0, 0, 0};
	Items items_;
	std::vector<int> offsets_; // 各行の上端部（bounds_.y からの相対、整数ピクセル）
	int itemHeight_ = 0;
	std::optional<ui::Index> hover_;
	std::optional<ui::Index> pressed_;

	bool Selectable(ui::Index index) const
	{ return index < items_.size() && !items_[index].separator && items_[index].enabled; }

	std::optional<ui::Index> FirstEnabled() const;

	// from の次の選択可能な項目を循環して探す。from が無い場合は先頭/末尾から。
	std::optional<ui::Index> NextEnabled(std::optional<ui::Index> from, int direction) const;

	std::optional<ui::Index> IndexAt(float x, float y) const;

	void Activate(std::optional<ui::Index> index);

  public:
	bool IsOpen() const { return open_; }

	void Close();

	// viewport は描画座標系（SDL3::Renderer::GetOutputSize() と同じ単位）で渡す。
	void Open(const SDL3::Point &at, const SDL3::Rect &viewport, SDL3::TTF::Font *font, Items items);

	// 開いている間はイベントを独占する。true を返したイベントは下のUIに渡さない。
	bool HandleEvent(const SDL_Event &event);

	void Draw(SDL3::Renderer &renderer, SDL3::TTF::Font *font, TextRenderer &textRenderer);
};
