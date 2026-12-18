#include "panel.h"

#include <utility>

void Panel::OpenDirectoryInNewTab(const std::filesystem::path &path)
{
	Tab next;
	next.Get().Model().open(path);
	next.SetTitle(Tab::TitleFromPath(next.Get().Model().current()));
	tab.push_back(std::move(next));
	focused = tab.size() - 1;
}

void Panel::OpenFileInNewTab(const std::filesystem::path &path)
{
	tab.push_back(Tab::CreateFileTab(path));
	focused = tab.size() - 1;
}

void Panel::OpenTextFileInNewTab(const std::filesystem::path &path, TextEncoding encoding)
{
	tab.push_back(Tab::CreateEditorTab(path, encoding));
	focused = tab.size() - 1;
}

void Panel::OpenCommandPromptTab(const std::filesystem::path &directory)
{
	tab.push_back(Tab::CreateCommandPromptTab(directory));
	focused = tab.size() - 1;
}

void Panel::CloseTab(ui::Index index)
{
	if (index >= tab.size()) return;
	tab.erase(tab.begin() + static_cast<std::ptrdiff_t>(index));
	if (tab.empty())
	{
		focused = 0;
		return;
	}
	if (index < focused) focused--;
	if (focused >= tab.size()) focused = tab.size() - 1;
}

void Panel::CloseOtherTabs(ui::Index keep)
{
	if (keep >= tab.size()) return;
	Tab kept = std::move(tab[keep]);
	tab.clear();
	tab.push_back(std::move(kept));
	focused = 0;
}

void Panel::CloseTabsToRight(ui::Index index)
{
	if (index + 1 >= tab.size()) return;
	tab.erase(tab.begin() + static_cast<std::ptrdiff_t>(index + 1), tab.end());
	if (focused >= tab.size()) focused = tab.size() - 1;
}

Tab Panel::TakeTab(ui::Index index)
{
	Tab taken = std::move(tab[index]);
	tab.erase(tab.begin() + static_cast<std::ptrdiff_t>(index));
	if (tab.empty()) { focused = 0; }
	else
	{
		if (index < focused) focused--;
		if (focused >= tab.size()) focused = tab.size() - 1;
	}
	return taken;
}

void Panel::InsertTab(ui::Index index, Tab t)
{
	if (index > tab.size()) index = tab.size();
	tab.insert(tab.begin() + static_cast<std::ptrdiff_t>(index), std::move(t));
	focused = index;
}

ui::Index Panel::MoveTab(ui::Index from, ui::Index to)
{
	if (from >= tab.size()) return focused;
	if (to > tab.size()) to = tab.size();
	if (to > from) to--;
	if (to == from)
	{
		focused = from;
		return focused;
	}
	Tab moved = std::move(tab[from]);
	tab.erase(tab.begin() + static_cast<std::ptrdiff_t>(from));
	if (to > tab.size()) to = tab.size();
	tab.insert(tab.begin() + static_cast<std::ptrdiff_t>(to), std::move(moved));
	focused = to;
	return focused;
}

void Panel::EnsureNotEmpty(Tab fallback)
{
	if (!tab.empty()) return;
	tab.push_back(std::move(fallback));
	focused = 0;
}
