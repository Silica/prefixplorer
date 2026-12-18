#include "session_controller.h"

#include <system_error>
#include <utility>

#include "path_util.h"

namespace
{
std::filesystem::path AbsoluteNormalized(const std::filesystem::path &path)
{
	std::error_code ec;
	const auto absolute = std::filesystem::absolute(path, ec);
	return ec ? path.lexically_normal() : absolute.lexically_normal();
}
} // namespace

void SessionController::SetFallbackPath(std::filesystem::path path)
{
	fallbackSessionPath_ = std::move(path);
	if (sessionPath_.empty()) sessionPath_ = fallbackSessionPath_;
}

void SessionController::ResolvePath(const config::Settings &settings, const std::filesystem::path &settingsPath)
{
	lastSavedState_.reset();
	lastSavedPath_.clear();
	if (settings.sessionFile.empty())
	{
		sessionPath_ = fallbackSessionPath_;
		return;
	}

	std::filesystem::path configured = PathFromUtf8(settings.sessionFile);
	if (!configured.is_absolute())
	{
		configured = settingsPath.parent_path() / configured;
		configured = AbsoluteNormalized(configured);
	}
	else
	{
		configured = configured.lexically_normal();
	}
	sessionPath_ = configured;
}

session::State SessionController::Capture(const std::array<Panel, PanelCount> &panels)
{
	session::State state;
	for (std::size_t panelIndex = 0; panelIndex < PanelCount; ++panelIndex)
	{
		const auto &source = panels[panelIndex];
		auto &destination = state[panelIndex];
		destination.activeTab = source.FocusedIndex();
		destination.tabs.reserve(source.Tabs().size());
		for (const auto &tab : source.Tabs())
		{
			session::TabKind kind = session::TabKind::Filer;
			TextEncoding encoding = TextEncoding::Utf8();
			switch (tab.Type())
			{
			case Tab::Kind::Filer: kind = session::TabKind::Filer; break;
			case Tab::Kind::TextEditor:
				kind = session::TabKind::Editor;
				encoding = tab.EditorContent().Encoding();
				break;
			case Tab::Kind::ImagePreview: kind = session::TabKind::ImagePreview; break;
			case Tab::Kind::CommandPrompt: kind = session::TabKind::CommandPrompt; break;
			}
			destination.tabs.push_back({kind, tab.Path(), encoding});
		}
	}
	return state;
}

SessionController::SaveResult SessionController::Save(const std::array<Panel, PanelCount> &panels, bool skipIfUnchanged)
{
	SaveResult result;
	const auto state = Capture(panels);
	if (skipIfUnchanged && lastSavedState_ && lastSavedPath_ == sessionPath_ && state == *lastSavedState_)
	{
		result.skipped = true;
		return result;
	}

	std::string error;
	if (session::Save(state, sessionPath_, error))
	{
		lastSavedState_ = state;
		lastSavedPath_ = sessionPath_;
		result.saved = true;
		return result;
	}

	if (sessionPath_ != fallbackSessionPath_ && !fallbackSessionPath_.empty())
	{
		result.usedFallback = true;
		result.error = error;
		sessionPath_ = fallbackSessionPath_;
		std::string fallbackError;
		if (session::Save(state, sessionPath_, fallbackError))
		{
			lastSavedState_ = state;
			lastSavedPath_ = sessionPath_;
			result.saved = true;
			return result;
		}
		result.saveError = fallbackError;
		return result;
	}

	result.saveError = error;
	return result;
}

SessionController::LoadResult SessionController::Load() const
{
	LoadResult result;
	std::error_code ec;
	if (!std::filesystem::exists(sessionPath_, ec))
	{
		if (ec)
		{
			result.status = LoadResult::Status::Error;
			result.error = "セッションファイルを確認できません: " + ec.message();
		}
		return result;
	}

	std::string error;
	if (!session::Load(result.state, sessionPath_, error))
	{
		result.status = LoadResult::Status::Error;
		result.error = error;
		return result;
	}
	result.status = LoadResult::Status::Loaded;
	return result;
}

void SessionController::Apply(const session::State &state, std::array<Panel, PanelCount> &panels)
{
	for (std::size_t panelIndex = 0; panelIndex < PanelCount; ++panelIndex)
	{
		auto &destination = panels[panelIndex];
		destination.Tabs().clear();
		for (const auto &savedTab : state[panelIndex].tabs)
		{
			Tab::Kind kind = Tab::Kind::Filer;
			switch (savedTab.kind)
			{
			case session::TabKind::Filer: kind = Tab::Kind::Filer; break;
			case session::TabKind::Editor: kind = Tab::Kind::TextEditor; break;
			case session::TabKind::ImagePreview: kind = Tab::Kind::ImagePreview; break;
			case session::TabKind::CommandPrompt: kind = Tab::Kind::CommandPrompt; break;
			}
			destination.Tabs().push_back(Tab::CreateRestoredTab(kind, savedTab.path, savedTab.encoding));
		}
		destination.Focus(state[panelIndex].activeTab);
	}
}

bool SessionController::ConsumeAutosaveTick(Uint64 nowTicks, bool enabled, Uint64 intervalMs)
{
	if (!enabled) return false;
	if (lastAutosaveTicks_ == 0 || nowTicks - lastAutosaveTicks_ >= intervalMs)
	{
		lastAutosaveTicks_ = nowTicks;
		return true;
	}
	return false;
}
