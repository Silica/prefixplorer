#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "SDL3-wrapper/SDL3.h"
#include "SDL3-wrapper/SDL3_ttf.h"

#include "action.h"
#include "directory_model.h"
#include "scrollbar.h"
#include "single_line_input.h"
#include "text_renderer.h"
#include "ui_types.h"

// 詳細表示（1行1ファイル）。".." は先頭の仮想行として描画し、
// クリック / Enter で親ディレクトリへ移動する操作として扱う。
class Filer
{
	struct Metrics
	{
		int lineHeight;
		int filterHeight;
		int headerHeight;
		ui::Count rows;
	};

	// 列幅・余白はフォントに合わせて変わるため settings.txt の filer_* で指定する。
	static constexpr int doubleClickCount = 2;

	DirectoryModel model_;
	ui::Index scroll_ = 0;
	ui::Count pageRows_ = 0;
	// 前回レイアウト時に画面内へ寄せたカーソル行とディレクトリ。
	// ホイールやタッチのスクロールではこれらが変わらないため、
	// カーソル移動やディレクトリ移動のときだけ画面を追従させる。
	ui::Index revealedCursor_ = 0;
	std::filesystem::path revealedPath_;
	bool cursorRevealed_ = false;
	bool filterActive_ = false;
	SingleLineInput filterInput_;
	bool draggingScroll_ = false;

	Metrics GetMetrics(SDL3::TTF::Font *font, int height) const;

	struct Columns
	{
		int nameX = 0;
		int typeLeft = 0;
		int typeRight = 0;
		int dateLeft = 0;
		int dateRight = 0;
		int sizeLeft = 0;
		int sizeRight = 0;
		bool showDetails = false;
	};

	Columns GetColumns(const SDL3::Rect &area) const;

	// 当たり判定は整数ピクセル。行が無い場所は nullopt。
	std::optional<ui::Index> RowAt(const SDL3::Point &point, const SDL3::Rect &area, SDL3::TTF::Font *font) const;

	static bool Contains(const SDL3::Rect &area, const SDL3::Point &point) { return area.PointInRect(point); }

  public:
	// 表示領域から行数を求め、選択行が見えるようにスクロール位置を更新する。
	// Draw はこの結果を読むだけにする。
	void UpdateLayout(const SDL3::Rect &area, SDL3::TTF::Font *font);

	// 内容側から App へ返す要求。グローバルの Action とは別物。
	enum class Request
	{
		None,
		OpenDirectoryInNewTab,
		OpenDirectoryInOppositePanel,
		OpenFileInNewTab,
		OpenFileInOppositePanel,
		ShowContextMenu,
		NewFile,
		NewFolder,
		Rename,
		Delete,
	};

	struct EventResult
	{
		bool handled = false;
		Request request = Request::None;
		std::filesystem::path path;
		// ShowContextMenu 用：クリック座標（整数ピクセル）と、行上かどうか
		SDL3::Point menuAt{0, 0};
		bool onEntry = false;
		// キーボード操作で開いた場合はカーソル行から座標を決める
		bool positionAtCursor = false;
		// 左ボタンで行を押したときのドラッグ候補。選択中の項目があればまとめて運ぶ。
		std::vector<std::filesystem::path> dragPaths;
	};

	SDL3::Rect ListArea(const SDL3::Rect &area, SDL3::TTF::Font *font) const;
	ScrollBar::Layout VScrollLayout(const SDL3::Rect &area, SDL3::TTF::Font *font) const;
	bool HandleScrollBarEvent(const SDL_Event &event, const SDL3::Rect &area, SDL3::TTF::Font *font,
							  EventResult &result);

	// キーボード・ゲームパッド・タッチから共通で呼ばれる操作。
	// 入力イベントそのものは受け取らない。
	EventResult PerformAction(Action action);

	// 行を開く要求を組み立てる。Action::Activate / ActivateInNewTab / ActivateInOppositePanel。
	EventResult ActivateRow(ui::Index row, Action action);

	// ドラッグ＆ドロップの当たり判定用。表示中の行だけを返す。
	std::optional<SortKey> HeaderSortKeyAt(const SDL3::Point &point, const SDL3::Rect &area,
										   SDL3::TTF::Font *textFont) const;

	std::optional<ui::Index> RowAtPoint(const SDL3::Point &point, const SDL3::Rect &area,
										SDL3::TTF::Font *textFont) const;

	SDL3::Rect RowRect(ui::Index row, const SDL3::Rect &area, SDL3::TTF::Font *textFont) const;

	DirectoryModel &Model() { return model_; }
	const DirectoryModel &Model() const { return model_; }
	bool FilterActive() const { return filterActive_; }

	EventResult HandleEventWithResult(const SDL_Event &event, const SDL3::Rect &area, SDL3::TTF::Font *textFont);

	void Draw(SDL3::Renderer &renderer, SDL3::Rect area, SDL3::TTF::Font *textFont, TextRenderer &textRenderer,
			  bool panelFocused = true);

	bool HandleEvent(const SDL_Event &event, const SDL3::Rect &area, SDL3::TTF::Font *textFont);
};
