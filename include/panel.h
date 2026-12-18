#pragma once

#include <cassert>
#include <cstddef>
#include <filesystem>
#include <utility>
#include <vector>

#include "tab.h"
#include "ui_types.h"

// パネルは3つ固定。添字としてではなく意味のある値として扱う。
enum class PanelId : std::size_t
{
	Left = 0,
	Right = 1,
	Bottom = 2,
};
constexpr std::size_t PanelCount = 3;
constexpr ui::Index ToIndex(PanelId id) { return static_cast<ui::Index>(id); }
constexpr bool IsFilerPanel(PanelId id) { return id != PanelId::Bottom; }
constexpr PanelId Opposite(PanelId id) { return id == PanelId::Left ? PanelId::Right : PanelId::Left; }

// 1つのパネルが持つタブ集合とフォーカス。描画やSDLには依存しない。
class Panel
{
	std::vector<Tab> tab;
	ui::Index focused = 0;
	int tabScroll_ = 0;

  public:
	Panel() { tab.emplace_back(); }
	explicit Panel(Tab first) { tab.push_back(std::move(first)); }

	Tab &Current()
	{
		assert(!tab.empty());
		assert(focused < tab.size());
		return tab[focused];
	}
	const Tab &Current() const
	{
		assert(!tab.empty());
		assert(focused < tab.size());
		return tab[focused];
	}
	std::vector<Tab> &Tabs() { return tab; }
	const std::vector<Tab> &Tabs() const { return tab; }
	ui::Index FocusedIndex() const { return focused; }
	int TabScroll() const { return tabScroll_; }
	void SetTabScroll(int px) { tabScroll_ = px < 0 ? 0 : px; }
	void ScrollTabs(int delta)
	{
		const int64_t next = static_cast<int64_t>(tabScroll_) + delta;
		tabScroll_ = next < 0 ? 0 : static_cast<int>(next);
	}

	void Focus(ui::Index index)
	{
		if (index < tab.size()) focused = index;
	}

	void FocusNext()
	{
		if (tab.size() <= 1) return;
		focused = focused + 1 >= tab.size() ? 0 : focused + 1;
	}

	void FocusPrevious()
	{
		if (tab.size() <= 1) return;
		focused = focused == 0 ? tab.size() - 1 : focused - 1;
	}

	void OpenDirectoryInNewTab(const std::filesystem::path &path);
	void OpenFileInNewTab(const std::filesystem::path &path);
	// 画像や .bat でも必ずエディタで開く。
	void OpenTextFileInNewTab(const std::filesystem::path &path, TextEncoding encoding);
	// directory が空ならプロセスのカレントディレクトリで開く。
	void OpenCommandPromptTab(const std::filesystem::path &directory = {});

	void CloseTab(ui::Index index);
	void CloseOtherTabs(ui::Index keep);
	void CloseTabsToRight(ui::Index index);

	// タブを取り出す（フォーカス調整のみ、空補充はしない）。
	Tab TakeTab(ui::Index index);
	// 指定位置へ挿入してそのタブをフォーカスする。
	void InsertTab(ui::Index index, Tab t);
	// 同一パネル内の並び替え。移動後のインデックスを返す。
	ui::Index MoveTab(ui::Index from, ui::Index to);

	// 閉じる/移動で空になったパネルへ補充タブを入れる。
	void EnsureNotEmpty(Tab fallback);
};
