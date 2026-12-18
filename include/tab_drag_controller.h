#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <optional>

#include "SDL3-wrapper/SDL3.h"
#include "SDL3-wrapper/SDL3_ttf.h"

#include "app_layout.h"
#include "panel.h"
#include "text_renderer.h"
#include "ui_types.h"

class TabDragController
{
  public:
	struct Result
	{
		bool consumed = false; // mouse up was handled by drag (active or armed)
		bool changed = false;  // tabs moved/reordered
		bool focusChanged = false;
		PanelId focusPanel = PanelId::Left;
	};

	using FallbackFactory = std::function<Tab(PanelId, const Tab &)>;
	using SyncPanelFn = std::function<void(PanelId)>;

	bool IsArmed() const { return state_.armed; }
	bool IsActive() const { return state_.active; }
	PanelId SourcePanel() const { return state_.sourcePanel; }

	void Cancel() { state_ = {}; }

	// タブ上で左ボタン押下時。ドラッグ開始の候補として記録する。
	// syncPanel はフォーカス移動後にタブスクロールを同期するために呼ぶ。
	bool Begin(std::array<Panel, PanelCount> &panels, PanelId id, const SDL3::Point &point, const AppLayout &layout,
			   const SyncPanelFn &syncPanel);

	// マウス移動。閾値を超えたら active になり、ドロップ先を更新する。
	// returns true when this controller consumed the motion (active drag).
	bool Update(const std::array<Panel, PanelCount> &panels, const SDL3::Point &point, const AppLayout &layout,
				int dragThreshold);

	// ボタン解放。active なら並べ替え/移動を適用する。
	Result Finish(std::array<Panel, PanelCount> &panels, const SDL3::Point &point, const AppLayout &layout,
				  const FallbackFactory &makeFallback);

	void Draw(SDL3::Renderer &r, const std::array<Panel, PanelCount> &panels, SDL3::TTF::Font *font,
			  TextRenderer &textRenderer, const AppLayout &layout) const;

  private:
	struct State
	{
		bool armed = false;
		bool active = false;
		SDL3::Point start{0, 0};
		SDL3::Point mouse{0, 0};
		PanelId sourcePanel = PanelId::Left;
		ui::Index sourceIndex = 0;
		PanelId hoverPanel = PanelId::Left;
		ui::Index insertIndex = 0; // target panel内の挿入位置
		bool overContent = false;  // content領域へドロップ => 末尾
		bool validTarget = false;
		SDL3::Point ghostOffset{0, 0}; // カーソルからゴースト左上へのオフセット
		SDL3::Rect sourceRect{0, 0, 0, 0};
	};

	void UpdateTarget(const std::array<Panel, PanelCount> &panels, const SDL3::Point &point, const AppLayout &layout);

	State state_;
};
