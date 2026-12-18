#include <doctest/doctest.h>

#include <filesystem>

#include "panel.h"
#include "test_support.h"

using namespace test_support;

namespace
{
Tab MakeFilerTab(const std::filesystem::path &path)
{
	Tab tab;
	tab.Get().Model().open(path);
	tab.SetTitle(Tab::TitleFromPath(tab.Get().Model().current()));
	return tab;
}
} // namespace

TEST_CASE("Panel: default constructed panel has one filer tab")
{
	Panel panel;
	CHECK(panel.Tabs().size() == 1);
	CHECK(panel.FocusedIndex() == 0);
	CHECK(panel.Current().IsFiler());
}

TEST_CASE("Panel: Focus clamps to existing tabs")
{
	Panel panel;
	panel.OpenCommandPromptTab(std::filesystem::path{});
	REQUIRE(panel.Tabs().size() == 2);
	panel.Focus(1);
	CHECK(panel.FocusedIndex() == 1);
	panel.Focus(99);
	CHECK(panel.FocusedIndex() == 1);
}

TEST_CASE("Panel: FocusNext/Previous wrap around and no-op on single tab")
{
	Panel panel;
	panel.FocusNext();
	panel.FocusPrevious();
	CHECK(panel.FocusedIndex() == 0);

	panel.OpenCommandPromptTab(std::filesystem::path{});
	panel.OpenCommandPromptTab(std::filesystem::path{});
	REQUIRE(panel.Tabs().size() == 3);
	panel.Focus(0);

	panel.FocusPrevious();
	CHECK(panel.FocusedIndex() == 2);
	panel.FocusNext();
	CHECK(panel.FocusedIndex() == 0);
	panel.FocusNext();
	CHECK(panel.FocusedIndex() == 1);
}

TEST_CASE("Panel: Open*InNewTab appends and focuses new tab")
{
	TempDir temp;
	const auto dir = temp.path() / "dir";
	std::filesystem::create_directory(dir);
	const auto file = temp.path() / "hello.txt";
	WriteFile(file, "hello");

	Panel panel;
	CHECK(panel.FocusedIndex() == 0);

	panel.OpenDirectoryInNewTab(dir);
	REQUIRE(panel.Tabs().size() == 2);
	CHECK(panel.FocusedIndex() == 1);
	CHECK(panel.Current().IsFiler());
	CHECK(panel.Current().FilerContent().Model().current() == dir);

	panel.OpenFileInNewTab(file);
	REQUIRE(panel.Tabs().size() == 3);
	CHECK(panel.FocusedIndex() == 2);
	CHECK(panel.Current().IsTextEditor());
	CHECK(panel.Current().Path() == file);

	panel.OpenTextFileInNewTab(file, TextEncoding::Utf8());
	REQUIRE(panel.Tabs().size() == 4);
	CHECK(panel.FocusedIndex() == 3);
	CHECK(panel.Current().IsTextEditor());

	panel.OpenCommandPromptTab(temp.path());
	REQUIRE(panel.Tabs().size() == 5);
	CHECK(panel.FocusedIndex() == 4);
	CHECK(panel.Current().IsCommandPrompt());
	CHECK(panel.Current().Path() == temp.path());
}

TEST_CASE("Panel: CloseTab adjusts focus and keeps empty state representable")
{
	Panel panel;
	panel.OpenCommandPromptTab(std::filesystem::path{});
	panel.OpenCommandPromptTab(std::filesystem::path{});
	REQUIRE(panel.Tabs().size() == 3);
	panel.Focus(2);

	panel.CloseTab(2);
	REQUIRE(panel.Tabs().size() == 2);
	CHECK(panel.FocusedIndex() == 1);

	panel.Focus(1);
	panel.CloseTab(0);
	REQUIRE(panel.Tabs().size() == 1);
	CHECK(panel.FocusedIndex() == 0);

	panel.CloseTab(0);
	CHECK(panel.Tabs().empty());
	CHECK(panel.FocusedIndex() == 0);

	// Closing out of range on empty is a no-op.
	panel.CloseTab(0);
	CHECK(panel.Tabs().empty());
}

TEST_CASE("Panel: CloseOtherTabs keeps selected tab and focuses it")
{
	Panel panel;
	panel.OpenCommandPromptTab(std::filesystem::path{});
	panel.OpenCommandPromptTab(std::filesystem::path{});
	panel.OpenCommandPromptTab(std::filesystem::path{});
	REQUIRE(panel.Tabs().size() == 4);
	panel.Focus(3);

	panel.CloseOtherTabs(2);
	REQUIRE(panel.Tabs().size() == 1);
	CHECK(panel.FocusedIndex() == 0);
	CHECK(panel.Current().IsCommandPrompt());

	// Out of range is a no-op.
	panel.CloseOtherTabs(5);
	CHECK(panel.Tabs().size() == 1);
}

TEST_CASE("Panel: CloseTabsToRight removes only tabs after index")
{
	Panel panel;
	panel.OpenCommandPromptTab(std::filesystem::path{});
	panel.OpenCommandPromptTab(std::filesystem::path{});
	panel.OpenCommandPromptTab(std::filesystem::path{});
	REQUIRE(panel.Tabs().size() == 4);
	panel.Focus(3);

	panel.CloseTabsToRight(1);
	REQUIRE(panel.Tabs().size() == 2);
	CHECK(panel.FocusedIndex() == 1);

	// Last tab / out of range is no-op.
	panel.CloseTabsToRight(1);
	CHECK(panel.Tabs().size() == 2);
	panel.CloseTabsToRight(99);
	CHECK(panel.Tabs().size() == 2);
}

TEST_CASE("Panel: TakeTab removes tab and adjusts focus without adding fallback")
{
	Panel panel;
	panel.OpenCommandPromptTab(std::filesystem::path{});
	panel.OpenCommandPromptTab(std::filesystem::path{});
	REQUIRE(panel.Tabs().size() == 3);
	panel.Focus(2);

	Tab taken = panel.TakeTab(1);
	CHECK(taken.IsCommandPrompt());
	REQUIRE(panel.Tabs().size() == 2);
	CHECK(panel.FocusedIndex() == 1);

	Tab last0 = panel.TakeTab(0);
	(void)last0;
	REQUIRE(panel.Tabs().size() == 1);
	CHECK(panel.FocusedIndex() == 0);

	Tab last = panel.TakeTab(0);
	(void)last;
	CHECK(panel.Tabs().empty());
	CHECK(panel.FocusedIndex() == 0);
}

TEST_CASE("Panel: InsertTab clamps index and focuses inserted tab")
{
	Panel panel;
	panel.Tabs().clear();
	panel.SetTabScroll(0);
	// start from empty (as after TakeTab)
	CHECK(panel.Tabs().empty());

	Tab a;
	a.SetTitle("a");
	panel.InsertTab(99, std::move(a)); // clamp to end
	REQUIRE(panel.Tabs().size() == 1);
	CHECK(panel.FocusedIndex() == 0);
	CHECK(panel.Current().Title() == "a");

	Tab b;
	b.SetTitle("b");
	panel.InsertTab(0, std::move(b));
	REQUIRE(panel.Tabs().size() == 2);
	CHECK(panel.FocusedIndex() == 0);
	CHECK(panel.Tabs()[0].Title() == "b");
	CHECK(panel.Tabs()[1].Title() == "a");
}

TEST_CASE("Panel: MoveTab reorders and reports/focuses moved tab")
{
	Panel panel;
	panel.Tabs().clear();
	for (int i = 0; i < 4; ++i)
	{
		Tab t;
		t.SetTitle(std::string(1, static_cast<char>('A' + i)));
		panel.Tabs().push_back(std::move(t));
	}
	panel.Focus(1);
	REQUIRE(panel.Tabs().size() == 4);

	// Move forward.
	const auto moved = panel.MoveTab(0, 3);
	CHECK(moved == 2);
	CHECK(panel.FocusedIndex() == 2);
	CHECK(panel.Tabs()[0].Title() == "B");
	CHECK(panel.Tabs()[1].Title() == "C");
	CHECK(panel.Tabs()[2].Title() == "A");
	CHECK(panel.Tabs()[3].Title() == "D");

	// Move backward.
	const auto movedBack = panel.MoveTab(2, 0);
	CHECK(movedBack == 0);
	CHECK(panel.FocusedIndex() == 0);
	CHECK(panel.Tabs()[0].Title() == "A");
	CHECK(panel.Tabs()[1].Title() == "B");

	// No-op / out of range.
	CHECK(panel.MoveTab(0, 0) == 0);
	CHECK(panel.MoveTab(99, 0) == 0);
}

TEST_CASE("Panel: EnsureNotEmpty inserts fallback only when empty")
{
	TempDir temp;
	Panel panel;
	panel.Tabs().clear();
	CHECK(panel.Tabs().empty());

	panel.EnsureNotEmpty(MakeFilerTab(temp.path()));
	REQUIRE(panel.Tabs().size() == 1);
	CHECK(panel.FocusedIndex() == 0);
	CHECK(panel.Current().IsFiler());

	Tab fallback;
	fallback.SetTitle("should-not-be-used");
	panel.EnsureNotEmpty(std::move(fallback));
	REQUIRE(panel.Tabs().size() == 1);
	CHECK(panel.Current().IsFiler());
}

TEST_CASE("Panel: tab scroll is clamped at zero")
{
	Panel panel;
	CHECK(panel.TabScroll() == 0);
	panel.ScrollTabs(30);
	CHECK(panel.TabScroll() == 30);
	panel.SetTabScroll(-1);
	CHECK(panel.TabScroll() == 0);
	panel.ScrollTabs(-100);
	CHECK(panel.TabScroll() == 0);
}
