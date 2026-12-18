#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "SDL3-wrapper/SDL3.h"
#include "SDL3-wrapper/SDL3_ttf.h"

#include "panel.h"
#include "scrollbar.h"
#include "ui_types.h"

// パネル・タブバー・コンテンツ領域の計算と当たり判定。
// App の可変状態には触れず、viewport / bottomPanelY / maximized / font だけで決まる。
// 描画そのものは持たず、App がこの結果を読んで描く。
struct AppLayout
{
	static constexpr ui::Count maxTabLabelChars = 26;
	static constexpr ui::Count tabLabelKeepChars = 23;
	static constexpr int tabBarInset = 2;
	static constexpr int tabMinWidth = 48;
	static constexpr int tabLabelPadding = 16;
	static constexpr int tabTextInsetX = 8;
	static constexpr int tabTextInsetY = 2;
	static constexpr int dividerHitHeight = 7;
	// 端の矢印の当たり領域。描画する矢印自体はもう少し小さく、当たりやすさを優先する。
	static constexpr int tabScrollArrowHitWidth = 20;

	SDL3::Rect viewport{0, 0, 0, 0};
	int bottomPanelY = 0;
	std::optional<PanelId> maximized;
	SDL3::TTF::Font *font = nullptr;

	static AppLayout Compute(SDL3::Renderer *renderer, SDL3::TTF::Font *textFont, int bottomPanelY,
							 std::optional<PanelId> maximized = std::nullopt)
	{
		AppLayout layout;
		layout.bottomPanelY = bottomPanelY;
		layout.maximized = maximized;
		layout.font = textFont;
		if (renderer)
		{
			const auto [width, height] = renderer->GetOutputSize();
			layout.viewport = {0, 0, width, height};
		}
		return layout;
	}

	bool IsMaximized() const { return maximized.has_value(); }
	bool IsVisible(PanelId id) const { return !maximized || *maximized == id; }

	// 上下の境界。どちらのパネルも minPanelHeight を下回らないようにする。
	int DividerY() const;

	SDL3::Rect TopArea(PanelId id) const;
	SDL3::Rect BottomArea() const;
	SDL3::Rect PanelArea(PanelId id) const;

	// 上下境界をドラッグするための領域。最大化中は無効。
	// 下部タブバーのクリックを邪魔しないよう、境界の上側を広めに取る。
	SDL3::Rect DividerHandle() const;

	bool IsOnDivider(const SDL3::Point &point) const { return DividerHandle().PointInRect(point); }

	int TabBarHeight() const;

	SDL3::Rect TabBarArea(const SDL3::Rect &area) const;
	SDL3::Rect ContentArea(const SDL3::Rect &area) const;

	static std::string TabLabel(const Tab &tab, ui::Index index) { return tab.Label(index); }

	// タブ幅の見積もりに使う表示名。UTF-8 の文字境界で切り詰める。
	static std::string TabDisplayLabel(const Tab &tab, ui::Index index);

	// 1 タブの幅。ラベルの見積もりはどの判定でも同じものを使う。
	int TabWidth(const Panel &p, ui::Index index) const;

	// スクロールを考慮したタブ矩形。矩形自身はバー外へ伸びることがあるため、
	// 当たり判定と描画は TabBarArea / TabScrollArrowArea で必ずクリップする。
	std::vector<SDL3::Rect> TabRects(const Panel &p, const SDL3::Rect &area) const;
	int TabStripWidth(const Panel &p) const;
	int MaxTabScroll(const Panel &p, const SDL3::Rect &area) const;
	int ClampTabScroll(const Panel &p, const SDL3::Rect &area, int scroll) const;
	// 指定タブが見えるように scroll を最小限だけ動かして返す。
	int ScrollToRevealTab(const Panel &p, const SDL3::Rect &area, ui::Index index, int scroll) const;

	// スクロール可能な方向の端に出る矢印の当たり領域。
	std::optional<SDL3::Rect> TabScrollArrowArea(const Panel &p, const SDL3::Rect &area, bool right) const;
	// タブバー用の小さな横スクロールバー。矢印より細い領域で位置だけを示す。
	ScrollBar::Layout TabScrollLayout(const Panel &p, const SDL3::Rect &area) const;

	// ホイール / 右スティック / タッチの横スワイプをタブバーのスクロール量へ。
	// 正なら右のタブを表示する方向。stepPx は 1 ノッチあたりのピクセル数。
	static int TabWheelPixels(const SDL_Event &event, int stepPx);

	// タブバー外 / 空き領域 / タブ / スクロール矢印 / スクロールバー を明確に区別する。
	struct TabBarHit
	{
		bool onBar = false;
		std::optional<ui::Index> tab;
		bool scrollLeft = false;
		bool scrollRight = false;
		bool scrollBar = false;
	};

	TabBarHit TabIndexAt(const Panel &p, PanelId id, const SDL3::Point &point) const;

	// タブバー内の挿入位置を返す。skipIndex が指定された場合はそのタブを列から除外して判定する。
	ui::Index TabInsertIndex(const Panel &p, PanelId id, const SDL3::Point &point,
							 std::optional<ui::Index> skipIndex = std::nullopt) const;
	// 挿入位置のキャレットX座標（パネルローカルの描画用）。
	int TabInsertX(const Panel &p, PanelId id, ui::Index insertIndex,
				   std::optional<ui::Index> skipIndex = std::nullopt) const;
};
