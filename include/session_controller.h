#pragma once

#include <array>
#include <filesystem>
#include <optional>
#include <string>

#include <SDL3/SDL_stdinc.h>

#include "panel.h"
#include "session_state.h"
#include "settings.h"

class SessionController
{
  public:
	struct SaveResult
	{
		bool saved = false;
		bool skipped = false;
		bool usedFallback = false;
		std::string error;     // failure, or primary error when fallback was used
		std::string saveError; // final error when save ultimately failed
	};

	struct LoadResult
	{
		enum class Status
		{
			Missing,
			Loaded,
			Error,
		};

		Status status = Status::Missing;
		std::string error;
		session::State state{};
	};

	void SetFallbackPath(std::filesystem::path path);
	void ResolvePath(const config::Settings &settings, const std::filesystem::path &settingsPath);

	const std::filesystem::path &Path() const { return sessionPath_; }

	static session::State Capture(const std::array<Panel, PanelCount> &panels);

	SaveResult Save(const std::array<Panel, PanelCount> &panels, bool skipIfUnchanged);
	LoadResult Load() const;
	static void Apply(const session::State &state, std::array<Panel, PanelCount> &panels);

	void ResetAutosave(Uint64 nowTicks) { lastAutosaveTicks_ = nowTicks; }
	bool ConsumeAutosaveTick(Uint64 nowTicks, bool enabled, Uint64 intervalMs);

  private:
	std::filesystem::path sessionPath_;
	std::filesystem::path fallbackSessionPath_;
	std::optional<session::State> lastSavedState_;
	std::filesystem::path lastSavedPath_;
	Uint64 lastAutosaveTicks_ = 0;
};
