#include "file_drop_controller.h"

#include <system_error>
#include <utility>

#include "theme.h"

void FileDropController::Arm(const SDL3::Point &start, PanelId sourcePanel, ui::Index sourceTabIndex,
							 const std::filesystem::path &sourceDir, std::vector<std::filesystem::path> paths)
{
	drag_ = {};
	drag_.armed = true;
	drag_.start = start;
	drag_.sourcePanel = sourcePanel;
	drag_.sourceTabIndex = sourceTabIndex;
	drag_.sourceDir = sourceDir;
	drag_.paths = std::move(paths);
	dropTarget_ = {};
}

bool FileDropController::Update(const SDL3::Point &point, const AppLayout &layout,
								const std::array<Panel, PanelCount> &panels, SDL3::TTF::Font *font, int dragThreshold)
{
	if (!drag_.armed && !drag_.active) return false;
	if (!drag_.active)
	{
		const int dx = point.point.x - drag_.start.point.x;
		const int dy = point.point.y - drag_.start.point.y;
		drag_.active = dx * dx + dy * dy >= dragThreshold * dragThreshold;
	}
	if (drag_.active)
	{
		dropTarget_ = ResolveDropTarget(point, layout, panels, font);
		return true;
	}
	return false;
}

FileDropController::DropTarget FileDropController::ResolveDropTarget(const SDL3::Point &point, const AppLayout &layout,
																	 const std::array<Panel, PanelCount> &panels,
																	 SDL3::TTF::Font *font)
{
	DropTarget target;
	for (const auto id : {PanelId::Left, PanelId::Right, PanelId::Bottom})
	{
		const auto area = layout.PanelArea(id);
		if (!area.PointInRect(point)) continue;

		const auto bar = layout.TabBarArea(area);
		if (bar.PointInRect(point))
		{
			target.kind = DropKind::TabBar;
			target.panel = id;
			target.rect = bar;
			return target;
		}

		const auto content = layout.ContentArea(area);
		if (!content.PointInRect(point)) return target;
		const auto &tab = panels[ToIndex(id)].Current();
		if (tab.IsFiler())
		{
			const auto &filer = tab.FilerContent();
			target.kind = DropKind::Filer;
			target.panel = id;
			target.directory = filer.Model().current();
			target.rect = content;
			if (const auto row = filer.RowAtPoint(point, content, font))
			{
				bool folderRow = false;
				if (filer.Model().isParentRow(*row))
				{
					target.directory = filer.Model().parent();
					folderRow = true;
				}
				else if (const auto *entry = filer.Model().entryAt(*row); entry)
				{
					std::error_code ec;
					const bool directory = entry->type == EntryType::Directory ||
										   (entry->type == EntryType::SymLink && fs::is_directory(entry->path, ec));
					if (directory)
					{
						target.directory = entry->path;
						folderRow = true;
					}
				}
				if (folderRow && !target.directory.empty()) target.rect = filer.RowRect(*row, content, font);
			}
			return target;
		}
		if (tab.IsCommandPrompt())
		{
			target.kind = DropKind::CommandPrompt;
			target.panel = id;
			target.rect = content;
			return target;
		}
		if (tab.IsTextEditor() || tab.IsImagePreview())
		{
			target.kind = DropKind::OpenInTab;
			target.panel = id;
			target.rect = content;
			return target;
		}
		return target;
	}
	return target;
}

FileDropController::DropAction FileDropController::Finish(const SDL3::Point &point, const AppLayout &layout,
														  const std::array<Panel, PanelCount> &panels,
														  SDL3::TTF::Font *font, SDL_Keymod modState)
{
	const auto target = ResolveDropTarget(point, layout, panels, font);
	const auto drag = std::move(drag_);
	drag_ = {};
	dropTarget_ = {};
	DropAction action;
	if (target.kind == DropKind::None || drag.paths.empty()) return action;

	const bool sameSourceTab = target.kind == DropKind::Filer && target.panel == drag.sourcePanel &&
							   panels[ToIndex(target.panel)].FocusedIndex() == drag.sourceTabIndex;
	action.panel = target.panel;
	action.focus = true;
	action.paths = std::move(drag.paths);

	switch (target.kind)
	{
	case DropKind::Filer:
		if (sameSourceTab && target.directory == drag.sourceDir) return action; // focus only
		action.type = DropAction::Type::Transfer;
		action.directory = target.directory;
		if ((modState & SDL_KMOD_CTRL) != 0) action.mode = file_ops::Mode::Copy;
		else if ((modState & SDL_KMOD_SHIFT) != 0) action.mode = file_ops::Mode::Move;
		else action.mode = SameVolume(drag.sourceDir, target.directory) ? file_ops::Mode::Move : file_ops::Mode::Copy;
		return action;
	case DropKind::CommandPrompt: action.type = DropAction::Type::InsertPromptPaths; return action;
	case DropKind::OpenInTab:
	case DropKind::TabBar: action.type = DropAction::Type::OpenPaths; return action;
	case DropKind::None: break;
	}
	action.focus = false;
	return action;
}

void FileDropController::Draw(SDL3::Renderer &r) const
{
	if (!drag_.active || dropTarget_.kind == DropKind::None) return;
	r.SetDrawColor(Theme::FocusedText);
	r.Rect(dropTarget_.rect);
	auto inner = dropTarget_.rect;
	inner.rect.x += 1;
	inner.rect.y += 1;
	inner.rect.w -= 2;
	inner.rect.h -= 2;
	if (inner.rect.w <= 0 || inner.rect.h <= 0) return;
	r.SetDrawColor(Theme::DisabledText);
	r.Rect(inner);
}
