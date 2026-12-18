#pragma once

#include <array>
#include <filesystem>
#include <vector>

#include "SDL3-wrapper/SDL3.h"
#include "SDL3-wrapper/SDL3_ttf.h"

#include "app_layout.h"
#include "file_operations.h"
#include "panel.h"
#include "ui_types.h"

class FileDropController
{
  public:
	enum class DropKind
	{
		None,
		Filer,
		CommandPrompt,
		OpenInTab,
		TabBar,
	};

	struct DropTarget
	{
		DropKind kind = DropKind::None;
		PanelId panel = PanelId::Left;
		std::filesystem::path directory;
		SDL3::Rect rect{0, 0, 0, 0};
	};

	struct DropAction
	{
		enum class Type
		{
			None,
			Transfer,
			InsertPromptPaths,
			OpenPaths,
		};

		Type type = Type::None;
		bool focus = false;
		PanelId panel = PanelId::Left;
		std::vector<std::filesystem::path> paths;
		std::filesystem::path directory;
		file_ops::Mode mode = file_ops::Mode::Copy;
	};

	bool IsArmed() const { return drag_.armed; }
	bool IsActive() const { return drag_.active; }

	void Cancel()
	{
		drag_ = {};
		dropTarget_ = {};
	}

	void Arm(const SDL3::Point &start, PanelId sourcePanel, ui::Index sourceTabIndex,
			 const std::filesystem::path &sourceDir, std::vector<std::filesystem::path> paths);

	// Returns true when the motion was consumed by an active drag.
	bool Update(const SDL3::Point &point, const AppLayout &layout, const std::array<Panel, PanelCount> &panels,
				SDL3::TTF::Font *font, int dragThreshold);

	// Resolves and clears drag state. Returns action to apply (may be None).
	DropAction Finish(const SDL3::Point &point, const AppLayout &layout, const std::array<Panel, PanelCount> &panels,
					  SDL3::TTF::Font *font, SDL_Keymod modState);

	void Draw(SDL3::Renderer &r) const;

	static DropTarget ResolveDropTarget(const SDL3::Point &point, const AppLayout &layout,
										const std::array<Panel, PanelCount> &panels, SDL3::TTF::Font *font);

  private:
	struct DragState
	{
		bool armed = false;
		bool active = false;
		SDL3::Point start{0, 0};
		PanelId sourcePanel = PanelId::Left;
		ui::Index sourceTabIndex = 0;
		std::filesystem::path sourceDir;
		std::vector<std::filesystem::path> paths;
	};

	static bool SameVolume(const std::filesystem::path &a, const std::filesystem::path &b)
	{
		const auto rootA = a.root_name();
		const auto rootB = b.root_name();
		return !rootA.empty() && rootA == rootB;
	}

	DragState drag_;
	DropTarget dropTarget_;
};
