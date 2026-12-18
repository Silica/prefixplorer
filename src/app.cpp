#include "app.h"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_mouse.h>
#include <algorithm>
#include <cctype>
#include <memory>
#include <system_error>
#include <utility>

#include "SDL3-wrapper/SDL3.h"
#include "file_kind.h"
#include "path_util.h"

namespace
{
constexpr Uint64 touchMouseSuppressMs = 150;
constexpr int touchMouseSlopPx = 10;

std::string LowerAscii(std::string text)
{
	std::transform(text.begin(), text.end(), text.begin(),
				   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return text;
}

bool IsRegularFile(const std::filesystem::path &path)
{
	std::error_code error;
	return std::filesystem::is_regular_file(path, error);
}

bool IsTtfFile(const std::filesystem::path &path)
{ return IsRegularFile(path) && LowerAscii(ToUtf8(path.extension())) == ".ttf"; }

bool IsTouchMouseEvent(const SDL_Event &event)
{
	switch (event.type)
	{
	case SDL_EVENT_MOUSE_MOTION: return event.motion.which == SDL_TOUCH_MOUSEID;
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP: return event.button.which == SDL_TOUCH_MOUSEID;
	case SDL_EVENT_MOUSE_WHEEL: return event.wheel.which == SDL_TOUCH_MOUSEID;
	default: return false;
	}
}

bool MouseEventPoint(const SDL_Event &event, SDL3::Point &point, SDL_WindowID &windowID)
{
	switch (event.type)
	{
	case SDL_EVENT_MOUSE_MOTION:
		point = ui::ToPoint(event.motion.x, event.motion.y);
		windowID = event.motion.windowID;
		return true;
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_BUTTON_UP:
		point = ui::ToPoint(event.button.x, event.button.y);
		windowID = event.button.windowID;
		return true;
	case SDL_EVENT_MOUSE_WHEEL:
		point = ui::ToPoint(event.wheel.mouse_x, event.wheel.mouse_y);
		windowID = event.wheel.windowID;
		return true;
	default: return false;
	}
}

class ScopedFlag
{
	bool &flag_;
	bool previous_;

  public:
	explicit ScopedFlag(bool &flag) : flag_(flag), previous_(flag) { flag_ = true; }
	~ScopedFlag() { flag_ = previous_; }
};

// 指定ディレクトリ直下の ttf をファイル名順で返す。走査できない場合は空。
std::vector<std::filesystem::path> FindTtfFiles(const std::filesystem::path &directory)
{
	std::vector<std::filesystem::path> files;
	std::error_code error;
	for (std::filesystem::directory_iterator
			 it(directory, std::filesystem::directory_options::skip_permission_denied, error),
		 end;
		 !error && it != end; it.increment(error))
	{
		if (IsTtfFile(it->path())) files.push_back(it->path());
	}
	std::sort(files.begin(), files.end(), [](const std::filesystem::path &a, const std::filesystem::path &b) {
		return ToUtf8(a.filename()) < ToUtf8(b.filename());
	});
	return files;
}

// 指定フォント → 実行ファイル / カレントディレクトリ直下の ttf → Arial の順に探す。
std::string FindFontFile(const std::string &requested)
{
	const auto base = PathFromUtf8(SDL3::SDL::GetBasePath());
	std::error_code cwdError;
	auto cwd = std::filesystem::current_path(cwdError);
	if (cwdError) cwd.clear();

	if (!requested.empty())
	{
		const auto requestedPath = PathFromUtf8(requested);
		std::vector<std::filesystem::path> candidates;
		if (requestedPath.is_absolute()) candidates.push_back(requestedPath);
		else
		{
			if (!base.empty()) candidates.push_back(base / requestedPath);
			if (!cwd.empty()) candidates.push_back(cwd / requestedPath);
		}
		for (const auto &candidate : candidates)
			if (IsRegularFile(candidate)) return ToUtf8(candidate);
	}

	std::vector<std::filesystem::path> directories;
	if (!base.empty()) directories.push_back(base);
	if (!cwd.empty() && (base.empty() || cwd != base)) directories.push_back(cwd);
	for (const auto &directory : directories)
	{
		const auto files = FindTtfFiles(directory);
		if (!files.empty()) return ToUtf8(files.front());
	}

	const auto arial = PathFromUtf8("C:\\Windows\\Fonts\\Arial.ttf");
	if (IsRegularFile(arial)) return ToUtf8(arial);
	return {};
}
} // namespace

std::string App::DescribeTabs(const std::vector<UnsavedTab> &tabs)
{
	std::string text;
	for (const auto &tab : tabs)
	{
		if (!text.empty()) text += "\n";
		text += "  \"" + tab.label + "\"";
	}
	return text;
}

std::vector<App::UnsavedTab> App::CollectUnsavedTabs(PanelId id, const std::vector<ui::Index> &indices) const
{
	std::vector<UnsavedTab> result;
	const auto &tabs = At(id).Tabs();
	for (const auto index : indices)
	{
		if (index >= tabs.size()) continue;
		const auto &tab = tabs[index];
		if (tab.IsTextEditor() && tab.EditorContent().IsModified()) result.push_back({id, index, tab.Label(index)});
	}
	return result;
}

std::vector<App::UnsavedTab> App::AllUnsavedTabs() const
{
	std::vector<UnsavedTab> result;
	for (const auto id : {PanelId::Left, PanelId::Right, PanelId::Bottom})
	{
		const auto &tabs = At(id).Tabs();
		for (ui::Index i = 0; i < tabs.size(); ++i)
		{
			const auto &tab = tabs[i];
			if (tab.IsTextEditor() && tab.EditorContent().IsModified()) result.push_back({id, i, tab.Label(i)});
		}
	}
	return result;
}

Tab App::MakeFallbackTab(PanelId id, const Tab &closed) const
{
	if (id == PanelId::Bottom)
	{
		return closed.IsCommandPrompt() ? Tab::CreateCommandPromptTab(closed.PromptContent().Directory())
										: Tab::CreateCommandPromptTab();
	}
	// 上パネルは原則ファイラーへ補充する。
	std::filesystem::path dir;
	if (closed.IsFiler()) dir = closed.FilerContent().Model().current();
	else if (closed.IsCommandPrompt()) dir = closed.PromptContent().Directory();
	else if (closed.IsTextEditor())
	{
		const auto &path = closed.EditorContent().Path();
		if (!path.empty()) dir = path.parent_path();
	}
	else if (closed.IsImagePreview())
	{
		const auto &path = closed.PreviewContent().Path();
		if (!path.empty()) dir = path.parent_path();
	}
	if (!dir.empty())
	{
		Tab t;
		t.Get().Model().open(dir);
		t.SetTitle(Tab::TitleFromPath(t.Get().Model().current()));
		return t;
	}
	return Tab{};
}

void App::EnsurePanelNotEmpty(PanelId id, Tab fallback) { At(id).EnsureNotEmpty(std::move(fallback)); }

void App::CloseTabs(PanelId id, std::vector<ui::Index> indices)
{
	if (indices.empty()) return;
	// 後ろから閉じると残るタブの添字がずれない。
	std::sort(indices.begin(), indices.end(), std::greater<ui::Index>());
	indices.erase(std::unique(indices.begin(), indices.end()), indices.end());
	auto &p = At(id);
	// 空になる場合に備えて補充元を決める（閉じないタブが残るならそれを優先）。
	Tab fallback = Tab{};
	bool needFallback = indices.size() >= p.Tabs().size();
	if (needFallback)
	{
		const auto pick = std::min(p.FocusedIndex(), p.Tabs().empty() ? ui::Index{0} : p.Tabs().size() - 1);
		if (pick < p.Tabs().size()) fallback = MakeFallbackTab(id, p.Tabs()[pick]);
		else fallback = id == PanelId::Bottom ? Tab::CreateCommandPromptTab() : Tab{};
	}
	for (const auto index : indices)
		if (index < p.Tabs().size()) p.CloseTab(index);
	if (p.Tabs().empty()) EnsurePanelNotEmpty(id, std::move(fallback));
	SyncTextInput();
}

void App::CloseTabWithFallback(PanelId id, ui::Index index)
{
	auto &p = At(id);
	if (index >= p.Tabs().size()) return;
	Tab fallback = MakeFallbackTab(id, p.Tabs()[index]);
	p.CloseTab(index);
	if (p.Tabs().empty()) EnsurePanelNotEmpty(id, std::move(fallback));
	SyncTextInput();
}

void App::ShowSaveError(const std::vector<UnsavedTab> &failed)
{
	std::string message = "保存に失敗しました。未保存のタブは開いたままです。\n";
	for (const auto &entry : failed)
	{
		message += "  \"" + entry.label + "\"";
		if (entry.index < At(entry.panel).Tabs().size())
		{
			const auto &tab = At(entry.panel).Tabs()[entry.index];
			if (tab.IsTextEditor() && !tab.EditorContent().Error().empty())
				message += ": " + tab.EditorContent().Error();
		}
		message += "\n";
	}
	if (!message.empty() && message.back() == '\n') message.pop_back();
	dialog_.Open("保存に失敗", message, {Dialog::Button::Make("閉じる", {}, Dialog::ButtonKind::Cancel)},
				 CurrentLayout().viewport, font.get());
}

void App::SaveEditor(TextEditor &editor)
{
	if (!editor.IsModified()) return;
	if (editor.Save()) return;
	if (!editor.NeedsEncodingConfirmation()) return;

	dialog_.Open("文字コードの確認",
				 "このファイルには指定の文字コードで保存できない文字が含まれています。\n"
				 "保存すると、その文字は '?' に置き換わります。",
				 {Dialog::Button::Make(
					  "? に置き換えて保存",
					  [this, &editor] {
						  if (!editor.SaveReplacingUnencodable())
							  dialog_.Open("保存に失敗", editor.Error(),
										   {Dialog::Button::Make("閉じる", {}, Dialog::ButtonKind::Cancel)},
										   CurrentLayout().viewport, font.get());
					  },
					  Dialog::ButtonKind::Default),
				  Dialog::Button::Make("キャンセル", {}, Dialog::ButtonKind::Cancel)},
				 CurrentLayout().viewport, font.get());
	SyncTextInput();
}

void App::ConfirmLossySave(const std::vector<UnsavedTab> &tabs, std::function<void()> onProceed)
{
	std::string message = "次のファイルには指定の文字コードで保存できない文字が含まれています。\n"
						  "保存すると、その文字は '?' に置き換わります。\n" +
						  DescribeTabs(tabs);
	dialog_.Open("文字コードの確認", std::move(message),
				 {Dialog::Button::Make(
					  "? に置き換えて保存",
					  [this, tabs, onProceed] {
						  std::vector<UnsavedTab> failed;
						  for (const auto &entry : tabs)
						  {
							  if (entry.index >= At(entry.panel).Tabs().size()) continue;
							  auto &tab = At(entry.panel).Tabs()[entry.index];
							  if (!tab.IsTextEditor()) continue;
							  auto &editor = tab.EditorContent();
							  if (editor.IsModified() && !editor.SaveReplacingUnencodable()) failed.push_back(entry);
						  }
						  if (failed.empty()) onProceed();
						  else ShowSaveError(failed);
					  },
					  Dialog::ButtonKind::Default),
				  Dialog::Button::Make("キャンセル", {}, Dialog::ButtonKind::Cancel)},
				 CurrentLayout().viewport, font.get());
	SyncTextInput();
}

void App::SaveTabs(const std::vector<UnsavedTab> &tabs, std::function<void()> onProceed)
{
	std::vector<UnsavedTab> failed;
	std::vector<UnsavedTab> lossy;
	for (const auto &entry : tabs)
	{
		if (entry.index >= At(entry.panel).Tabs().size()) continue;
		auto &tab = At(entry.panel).Tabs()[entry.index];
		if (!tab.IsTextEditor()) continue;
		auto &editor = tab.EditorContent();
		if (!editor.IsModified()) continue;
		if (editor.Save()) continue;
		if (editor.NeedsEncodingConfirmation()) lossy.push_back(entry);
		else failed.push_back(entry);
	}
	if (!failed.empty()) ShowSaveError(failed);
	else if (!lossy.empty()) ConfirmLossySave(lossy, std::move(onProceed));
	else onProceed();
}

void App::ConfirmUnsaved(const std::string &title, const std::vector<UnsavedTab> &tabs, const std::string &verb,
						 const std::string &discardLabel, std::function<void()> onProceed)
{
	const auto saveLabel = tabs.size() == 1 ? "保存して" + verb : "すべて保存して" + verb;
	std::string message =
		tabs.size() == 1 ? "\"" + tabs.front().label + "\" には未保存の変更があります。" + verb + "前に保存しますか？"
						 : "次のタブには未保存の変更があります。" + verb + "前に保存しますか？\n" + DescribeTabs(tabs);
	dialog_.Open(
		title, message,
		{
			Dialog::Button::Make(
				saveLabel, [this, tabs, onProceed] { SaveTabs(tabs, onProceed); }, Dialog::ButtonKind::Default),
			Dialog::Button::Make(discardLabel, [onProceed] { onProceed(); }),
			Dialog::Button::Make("キャンセル", {}, Dialog::ButtonKind::Cancel),
		},
		CurrentLayout().viewport, font.get());
}

void App::RequestQuit()
{
	if (quitConfirmed_) return;
	auto dirty = AllUnsavedTabs();
	if (dirty.empty())
	{
		CompleteQuit();
		return;
	}
	ConfirmUnsaved("アプリの終了", dirty, "終了", "保存せずに終了", [this] { CompleteQuit(); });
}

void App::CompleteQuit() { SaveSession(true); }

void App::ResolveSessionPath(const config::Settings &settings) { session_.ResolvePath(settings, settingsPath_); }

void App::SaveSession(bool quitting, bool skipIfUnchanged)
{
	const auto result = session_.Save(panel, skipIfUnchanged);
	if (result.skipped) return;
	if (result.usedFallback && !result.error.empty())
		SDL3::SDL::Log("セッション保存先へ保存できないため規定先へ切り替えます: " + result.error);
	if (!result.saveError.empty())
	{
		SDL3::SDL::Log("セッション保存に失敗: " + result.saveError);
		if (quitting)
		{
			dialog_.Open("セッション保存に失敗", result.saveError + "\n終了を続ける場合は「終了」を選択してください。",
						 {Dialog::Button::Make(
							  "終了", [this] { quitConfirmed_ = true; }, Dialog::ButtonKind::Default),
						  Dialog::Button::Make("キャンセル", {}, Dialog::ButtonKind::Cancel)},
						 CurrentLayout().viewport, font.get());
		}
		return;
	}
	if (quitting) quitConfirmed_ = true;
}

void App::RestoreSession()
{
	const auto result = session_.Load();
	if (result.status == SessionController::LoadResult::Status::Missing) return;
	if (result.status == SessionController::LoadResult::Status::Error)
	{
		SDL3::SDL::Log(result.error);
		return;
	}
	SessionController::Apply(result.state, panel);
}

void App::RequestCloseTabs(PanelId id, std::vector<ui::Index> indices)
{
	if (indices.empty()) return;
	auto dirty = CollectUnsavedTabs(id, indices);
	if (dirty.empty())
	{
		CloseTabs(id, std::move(indices));
		return;
	}
	ConfirmUnsaved("未保存の変更", dirty, "閉じる", "保存しない", [this, id, indices] { CloseTabs(id, indices); });
}

void App::SyncTextInput()
{
	const bool wanted = dialog_.WantsTextInput() || At(focused).Current().AcceptsTextInput();
	if (wanted == textInputActive_) return;
	textInputActive_ = wanted;
	if (!window) return;
	if (wanted) window->StartTextInput();
	else window->StopTextInput();
}

void App::SetFocus(PanelId next)
{
	// 最大化中は表示するパネルもフォーカスに追従させる。
	if (maximized_) maximized_ = next;
	if (next == focused) return;
	if (IsFilerPanel(next)) activeFiler = next;
	focused = next;
	SyncTextInput();
}

void App::TogglePanelMaximized(PanelId id)
{
	if (maximized_ && *maximized_ == id) maximized_.reset();
	else maximized_ = id;
	if (maximized_) SetFocus(id);
	resizingBottom_ = false;
	dividerHovered_ = false;
	ApplyCursor();
	SyncTextInput();
}

void App::ResizeBottomTo(int y)
{
	const int height = CurrentLayout().viewport.rect.h;
	const int min = config::Current().minPanelHeight;
	const int upper = std::max(0, height - min);
	if (upper < min) return;
	bottom_panel_ypos = std::clamp(y, min, upper);
}

void App::ApplyCursor()
{
	if (!resizeCursor_ || !*resizeCursor_) return;
	const bool resize = resizingBottom_ || dividerHovered_;
	resize ? resizeCursor_->Set() : SDL3::Cursor::Reset();
}

bool App::IsSteamGameMode()
{
	const auto has = [](const char *name) {
		const char *value = SDL_getenv(name);
		return value && *value != '\0';
	};
	const auto contains = [](const char *name, const char *needle) {
		const char *value = SDL_getenv(name);
		return value && std::string(value).find(needle) != std::string::npos;
	};

	// SteamOS のゲームモードは gamescope セッション上で動く。Desktop モードでも
	// SteamDeck=1 は立つため、それ単体ではゲームモードと判定しない。
	// 代表的な環境変数を heuristic として見る（100% の保証はない）。
	if (has("SteamGamepadUI")) return true;
	if (has("GAMESCOPE_WAYLAND_DISPLAY")) return true;
	if (contains("XDG_CURRENT_DESKTOP", "gamescope")) return true;
	if (contains("XDG_SESSION_DESKTOP", "gamescope")) return true;
	if (contains("DESKTOP_SESSION", "gamescope")) return true;
	return false;
}

void App::ToggleFullscreen()
{
	if (!window) return;
	const bool next = !window->IsFullscreen();
	if (!window->SetFullscreen(next)) SDL3::SDL::LogError();
}

void App::UpdateDividerHover(const SDL3::Point &point)
{
	const bool onDivider = CurrentLayout().IsOnDivider(point);
	if (onDivider == dividerHovered_) return;
	dividerHovered_ = onDivider;
	ApplyCursor();
}

void App::PinchZoom(float factor, const SDL3::Point &point)
{
	// モーダル表示中は下の UI を操作させない。
	if (dialog_.IsOpen() || contextMenu_.IsOpen()) return;

	const auto layout = CurrentLayout();
	for (const auto id : {PanelId::Left, PanelId::Right, PanelId::Bottom})
	{
		if (!layout.IsVisible(id) || !layout.PanelArea(id).PointInRect(point)) continue;
		auto &current = At(id).Current();
		if (current.IsImagePreview()) current.PreviewContent().ZoomBy(factor, point);
		return;
	}
}

TouchInput::DragMode App::TouchDragMode(const SDL3::Point &point) const
{
	// モーダル表示中は下の UI を操作させない。ダイアログは指の縦移動で
	// 本文をスクロールできるようにし、メニューはドラッグ自体を無視する。
	if (dialog_.IsOpen()) return TouchInput::DragMode::ScrollReversed;
	if (contextMenu_.IsOpen()) return TouchInput::DragMode::None;

	const auto layout = CurrentLayout();
	if (layout.IsOnDivider(point)) return TouchInput::DragMode::Mouse;

	for (const auto id : {PanelId::Left, PanelId::Right, PanelId::Bottom})
	{
		if (!layout.IsVisible(id) || !layout.PanelArea(id).PointInRect(point)) continue;
		// タブバーは並べ替え、画像はパンで既存の左ドラッグを使う。
		if (layout.TabIndexAt(At(id), id, point).onBar) return TouchInput::DragMode::Mouse;
		if (At(id).Current().IsImagePreview()) return TouchInput::DragMode::Mouse;
		// 一覧・エディタ・出力はドラッグでスクロールする。
		return TouchInput::DragMode::Scroll;
	}
	return TouchInput::DragMode::None;
}

void App::OpenSettings(PanelId promptPanel)
{
	auto &prompt = At(promptPanel).Current().PromptContent();
	std::error_code ec;
	if (!std::filesystem::exists(settingsPath_, ec))
	{
		if (ec)
		{
			prompt.Print("settings: ファイルを確認できません: " + ec.message());
			return;
		}

		auto initial = config::Current();
		const auto [width, height] = window->GetSize();
		initial.windowWidth = width;
		initial.windowHeight = height;
		initial.bottomPanelY = bottom_panel_ypos;
		initial.Normalize();
		if (!config::Save(initial, settingsPath_))
		{
			prompt.Print("settings: ファイルを作成できません: " + ToUtf8(settingsPath_));
			return;
		}
	}
	else if (!std::filesystem::is_regular_file(settingsPath_, ec) || ec)
	{
		prompt.Print("settings: 通常のファイルではありません: " + ToUtf8(settingsPath_));
		return;
	}

	const auto target = focused == PanelId::Bottom ? activeFiler : focused;
	OpenFileInPanel(target, settingsPath_);
	SetFocus(target);
}

void App::ReloadSettings(PanelId promptPanel)
{
	auto &prompt = At(promptPanel).Current().PromptContent();
	config::Settings loaded;
	if (!config::Load(loaded, settingsPath_))
	{
		prompt.Print("settings load: ファイルを読み込めません: " + ToUtf8(settingsPath_));
		return;
	}

	std::unique_ptr<SDL3::TTF::Font> replacementFont;
	const auto fontPath = FindFontFile(loaded.fontFile);
	if (!fontPath.empty())
	{
		replacementFont = std::make_unique<SDL3::TTF::Font>(fontPath, ui::ToFloat(loaded.fontSize));
		if (!*replacementFont)
		{
			prompt.Print("settings load: フォントを読み込めません: " + fontPath);
			return;
		}
		replacementFont->SetHinting(TTF_HINTING_LIGHT);
	}

	if (!window->SetSize(loaded.windowWidth, loaded.windowHeight))
	{
		prompt.Print("settings load: ウインドウサイズを変更できません");
		return;
	}

	font = std::move(replacementFont);
	config::Apply(std::move(loaded));
	const auto &cfg = config::Current();
	ResolveSessionPath(cfg);
	session_.ResetAutosave(SDL_GetTicks());
	bottom_panel_ypos = cfg.bottomPanelY;
	textRenderer_.Clear();
	textRenderer_.SetLimits(cfg.textCacheMaxEntries, cfg.textCacheMaxBytes);
	prompt.Print("settings load: 設定を反映しました");
}

bool App::IsRunnableFile(const std::filesystem::path &path) const
{ return GetRunnableFile(path) != RunnableFile::None; }

void App::OpenFileInPanel(PanelId id, const std::filesystem::path &path) { actions_.OpenFileInPanel(id, path); }

bool App::PerformAction(Action action) { return actions_.Perform(action); }

void App::OpenEditorInPanel(PanelId id, const std::filesystem::path &path, TextEncoding encoding)
{ At(id).OpenTextFileInNewTab(path, encoding); }

void App::RefreshFilers()
{
	for (const auto id : {PanelId::Left, PanelId::Right, PanelId::Bottom})
		for (auto &tab : At(id).Tabs())
			if (tab.IsFiler()) tab.FilerContent().Model().refresh();
}

void App::BeginTransfer(std::vector<std::filesystem::path> paths, const std::filesystem::path &destination,
						file_ops::Mode mode)
{ transfer_.Begin(dialog_, CurrentLayout().viewport, font.get(), std::move(paths), destination, mode); }

// フレームごとに時間予算の範囲で項目を処理する。
void App::AdvanceTransfer()
{
	transfer_.Advance(dialog_, CurrentLayout().viewport, font.get(), [this] { RefreshFilers(); });
}

void App::ApplyFileDropAction(const FileDropController::DropAction &action)
{
	if (action.focus) SetFocus(action.panel);
	switch (action.type)
	{
	case FileDropController::DropAction::Type::None: return;
	case FileDropController::DropAction::Type::Transfer:
		BeginTransfer(action.paths, action.directory, action.mode);
		return;
	case FileDropController::DropAction::Type::InsertPromptPaths: {
		auto &tab = At(action.panel).Current();
		if (tab.IsCommandPrompt()) tab.PromptContent().InsertPaths(action.paths);
		SyncTextInput();
		return;
	}
	case FileDropController::DropAction::Type::OpenPaths:
		for (const auto &path : action.paths)
		{
			std::error_code ec;
			if (fs::is_directory(path, ec)) At(action.panel).OpenDirectoryInNewTab(path);
			else At(action.panel).OpenFileInNewTab(path);
		}
		SyncTextInput();
		return;
	}
}

void App::DrawPanelBorders(SDL3::Renderer &r, const AppLayout &layout) const
{
	for (const auto id : {PanelId::Left, PanelId::Right, PanelId::Bottom})
	{
		if (!layout.IsVisible(id)) continue;
		r.SetDrawColor(Theme::DisabledText);
		r.Rect(layout.PanelArea(id));
	}

	if (!layout.IsVisible(focused)) return;
	const auto area = layout.PanelArea(focused);
	r.SetDrawColor(Theme::FocusAccent);
	r.Rect(area);

	auto inner = area;
	inner.rect.x += 1;
	inner.rect.y += 1;
	inner.rect.w -= 2;
	inner.rect.h -= 2;
	if (inner.rect.w <= 0 || inner.rect.h <= 0) return;
	r.Rect(inner);
}

void App::DrawTabDrag(SDL3::Renderer &r, const AppLayout &layout)
{ tabDrag_.Draw(r, panel, font.get(), textRenderer_, layout); }

void App::SyncTabScroll(PanelId id, Panel &p, const AppLayout &layout, const SDL3::Rect &area)
{
	const auto bar = layout.TabBarArea(area);
	const int stripWidth = layout.TabStripWidth(p);
	const bool panelFocused = focused == id;
	auto &sync = tabScrollSync_[ToIndex(id)];
	const bool changed = !sync.valid || sync.panelFocused != panelFocused || sync.focusedTab != p.FocusedIndex() ||
						 sync.tabCount != p.Tabs().size() || sync.barWidth != bar.rect.w ||
						 sync.stripWidth != stripWidth;
	// 手動スクロール中はここで戻さない。構造やフォーカスが変わった時だけ追従させる。
	if (changed) p.SetTabScroll(layout.ScrollToRevealTab(p, area, p.FocusedIndex(), p.TabScroll()));
	else p.SetTabScroll(layout.ClampTabScroll(p, area, p.TabScroll()));
	sync = {true, panelFocused, p.FocusedIndex(), p.Tabs().size(), bar.rect.w, stripWidth};
}

void App::ScrollTabBar(PanelId id, int deltaPx)
{
	if (deltaPx == 0) return;
	const auto layout = CurrentLayout();
	const auto area = layout.PanelArea(id);
	auto &p = At(id);
	p.ScrollTabs(deltaPx);
	p.SetTabScroll(layout.ClampTabScroll(p, area, p.TabScroll()));
	// 手動スクロールは次の描画で取り消さない（ホイールで別パネルへフォーカスが
	// 移った場合も、この時点のフォーカス状態を覚えておく）。
	tabScrollSync_[ToIndex(id)] = {true,
								   focused == id,
								   p.FocusedIndex(),
								   p.Tabs().size(),
								   layout.TabBarArea(area).rect.w,
								   layout.TabStripWidth(p)};
}

void App::DrawTabs(SDL3::Renderer &r, PanelId id, const SDL3::Rect &area, bool panelFocused, const AppLayout &layout)
{
	auto &p = At(id);
	const auto bar = layout.TabBarArea(area);
	r.SetDrawColor(panelFocused ? Theme::ActivePanelBackGround : Theme::BackGround);
	r.FillRect(bar);
	if (panelFocused)
	{
		const int accentHeight = std::min(2, bar.rect.h);
		r.SetDrawColor(Theme::FocusAccent);
		r.FillRect(SDL3::Rect{bar.rect.x, bar.rect.y + bar.rect.h - accentHeight, bar.rect.w, accentHeight});
	}
	else
	{
		r.SetDrawColor(Theme::DisabledText);
		r.Line(ui::ToFPoint({bar.rect.x, bar.rect.y + bar.rect.h - 1}),
			   ui::ToFPoint({bar.rect.x + bar.rect.w, bar.rect.y + bar.rect.h - 1}));
	}

	SyncTabScroll(id, p, layout, area);
	const auto rects = layout.TabRects(p, area);
	{
		auto barClip = r.EnterClip(bar);
		for (ui::Index i = 0; i < rects.size(); ++i)
		{
			const bool active = i == p.FocusedIndex();
			const bool focusedTab = active && panelFocused;
			const auto &tabRect = rects[i];
			// 完全にバー外なら描画もスキップ
			if (tabRect.rect.x + tabRect.rect.w <= bar.rect.x || tabRect.rect.x >= bar.rect.x + bar.rect.w) continue;
			r.SetDrawColor(active ? Theme::FocusedTextBackGround : Theme::BackGround);
			r.FillRect(tabRect);
			r.SetDrawColor(focusedTab ? Theme::FocusAccent : Theme::DisabledText);
			r.Rect(tabRect);
			textRenderer_.Draw(r, font.get(), AppLayout::TabDisplayLabel(p.Tabs()[i], i),
							   {tabRect.rect.x + AppLayout::tabTextInsetX, tabRect.rect.y + AppLayout::tabTextInsetY},
							   active ? Theme::FocusedText : Theme::Text);
		}
	}

	// 隠れたタブがある方向の矢印。当たり領域も兼ねるのでタブの上に描く。
	const auto drawArrow = [&](bool right) {
		const auto arrow = layout.TabScrollArrowArea(p, area, right);
		if (!arrow) return;
		auto clip = r.EnterClip(*arrow);
		r.SetDrawColor(panelFocused ? Theme::ActivePanelBackGround : Theme::BackGround);
		r.FillRect(*arrow);
		if (panelFocused)
		{
			const int accentHeight = std::min(2, bar.rect.h);
			r.SetDrawColor(Theme::FocusAccent);
			r.FillRect(SDL3::Rect{arrow->rect.x, bar.rect.y + bar.rect.h - accentHeight, arrow->rect.w, accentHeight});
		}
		const int yMid = arrow->rect.y + arrow->rect.h / 2;
		const int tip = right ? arrow->rect.x + arrow->rect.w - 6 : arrow->rect.x + 5;
		const int base = right ? tip - 5 : tip + 5;
		r.SetDrawColor(Theme::FocusedText);
		r.Line(ui::ToFPoint({tip, yMid}), ui::ToFPoint({base, yMid - 4}));
		r.Line(ui::ToFPoint({tip, yMid}), ui::ToFPoint({base, yMid + 4}));
	};
	drawArrow(false);
	drawArrow(true);

	// タブが多いときの位置表示（細い横バー）。タブ操作の邪魔にならないよう最小限。
	const auto tabScroll = layout.TabScrollLayout(p, area);
	if (tabScroll.visible)
	{
		auto clip = r.EnterClip(bar);
		ScrollBar::Draw(r, tabScroll, false);
	}
}

bool App::DispatchToFocused(const SDL_Event &event)
{
	const auto layout = CurrentLayout();
	const auto contentArea = layout.ContentArea(layout.PanelArea(focused));
	const bool wasFiler = At(focused).Current().IsFiler();
	const auto sourceDir = wasFiler ? At(focused).Current().FilerContent().Model().current() : std::filesystem::path{};
	const auto result = At(focused).Current().HandleEvent(event, contentArea, font.get());

	if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT && result.filer &&
		!result.filer->dragPaths.empty())
	{
		fileDrop_.Arm(ui::ToPoint(event.button.x, event.button.y), focused, At(focused).FocusedIndex(), sourceDir,
					  result.filer->dragPaths);
	}

	const bool consumed = actions_.ApplyTabResult(focused, result);
	SyncTextInput();
	return consumed;
}

void App::OpenGamepad(SDL_JoystickID id)
{
	if (!SDL_IsGamepad(id)) return;
	for (const auto &pad : gamepads_)
	{
		if (pad->GetID() == id) return;
	}
	gamepads_.emplace_back(std::make_unique<SDL3::Gamepad>(id));
	if (!gamepads_.back() || !*gamepads_.back())
	{
		SDL3::SDL::LogError();
		gamepads_.pop_back();
		return;
	}
	gamepadTriggerStates_.push_back({id});
}

void App::CloseGamepad(SDL_JoystickID id)
{
	std::erase_if(gamepads_, [id](const auto &pad) { return pad->GetID() == id; });
	std::erase_if(gamepadTriggerStates_, [id](const auto &state) { return state.id == id; });
	std::erase_if(gamepadButtonRepeats_, [id](const auto &state) { return state.id == id; });
}

SDL_AppResult App::Init(int argc, char *argv[])
{
	using namespace SDL3;

	// 起動時の設定ファイルを記録し、コマンドプロンプトからも同じファイルを操作する。
	config::Settings loaded;
	bool found = false;
	const auto basePath = PathFromUtf8(SDL::GetBasePath());
	const auto defaultPath =
		basePath.empty() ? PathFromUtf8(config::defaultFileName) : basePath / config::defaultFileName;
	session_.SetFallbackPath(basePath.empty() ? PathFromUtf8("session.txt") : basePath / "session.txt");
	if (argc > 1 && argv[1] && *argv[1])
	{
		settingsPath_ = PathFromUtf8(argv[1]);
		found = config::Load(loaded, settingsPath_);
		if (!found) SDL::Log(std::string("設定ファイルを読み込めません: ") + argv[1]);
	}
	if (!found)
	{
		settingsPath_ = defaultPath;
		found = config::Load(loaded, settingsPath_);
		if (!found)
		{
			settingsPath_ = PathFromUtf8(config::defaultFileName);
			found = config::Load(loaded, settingsPath_);
		}
	}
	if (!found) settingsPath_ = defaultPath;
	std::error_code settingsPathError;
	const auto absoluteSettingsPath = std::filesystem::absolute(settingsPath_, settingsPathError);
	if (!settingsPathError) settingsPath_ = absoluteSettingsPath.lexically_normal();
	config::Apply(std::move(loaded));
	const auto &cfg = config::Current();
	ResolveSessionPath(cfg);
	session_.ResetAutosave(SDL_GetTicks());
	textRenderer_.SetLimits(cfg.textCacheMaxEntries, cfg.textCacheMaxBytes);
	bottom_panel_ypos = cfg.bottomPanelY;

	window = std::make_unique<Window>("Prefix Explorer", cfg.windowWidth, cfg.windowHeight,
									  SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
	if (!*window)
	{
		SDL::LogError();
		return SDL_APP_FAILURE;
	}
	renderer = std::make_unique<Renderer>(*window);
	if (!*renderer)
	{
		SDL::LogError();
		return SDL_APP_FAILURE;
	}
	renderer->SetVSync(vsync);
	resizeCursor_ = std::make_unique<SDL3::Cursor>(SDL_SYSTEM_CURSOR_NS_RESIZE);
	if (!*resizeCursor_)
	{
		SDL::LogError();
		resizeCursor_.reset();
	}

	if (IsSteamGameMode()) { window->SetFullscreen(true); }

	// タッチは既存のマウス処理を再利用する。指を動かしたときの意味だけ
	// 場所に応じてスクロール / 左ドラッグへ振り分ける。
	touch_ = std::make_unique<TouchInput>(
		[this](const SDL_Event &event) {
			SDL_Event copy = event;
			ScopedFlag dispatchingTouchMouseEvent(dispatchingTouchMouseEvent_);
			HandleEvent(copy);
		},
		[this](const SDL3::Point &point) { return TouchDragMode(point); },
		[this](float factor, const SDL3::Point &center) { PinchZoom(factor, center); });

	// 起動時点で接続済みのゲームパッドも開く。
	for (const auto id : SDL3::Gamepad::Gets()) OpenGamepad(id);

	ttf = std::make_unique<TTF::Init>();
	if (!*ttf)
	{
		SDL::LogError();
		SDL::Log("SDL_ttf を初期化できないため ASCII フォールバックで描画します");
	}
	else
	{
		const auto fontPath = FindFontFile(cfg.fontFile);
		if (!fontPath.empty()) font = std::make_unique<TTF::Font>(fontPath, ui::ToFloat(cfg.fontSize));
		if (!font || !*font)
		{
			SDL::Log("フォントを読み込めないため ASCII フォールバックで描画します");
			font.reset();
		}
		else
		{
			font->SetHinting(TTF_HINTING_LIGHT);
		}
	}
	RestoreSession();
	SDL3::Surface icon{8, 8, SDL3::PixelFormat::RGBA32};
	if (icon)
	{
		icon.Fill({0, 0, 0, 0});
		const char *iconchar = "00000000"
							   "11100000"
							   "12211111"
							   "12222221"
							   "12222221"
							   "12222221"
							   "12222221"
							   "11111111";
		for (int y = 0; y < 8; ++y)
		{
			for (int x = 0; x < 8; ++x)
			{
				const char c = iconchar[y * 8 + x];
				if (c == '1') icon.WritePixel({x, y}, {0, 0, 0, 255});
				else if (c == '2') icon.WritePixel({x, y}, {255, 255, 0, 255});
			}
		}
		window->SetIcon(icon);
	}
	window->Show();
	previousTicks_ = SDL_GetTicks();

	return SDL_APP_CONTINUE;
}

SDL_AppResult App::HandleEvent(SDL_Event &event)
{
	// SDL/OS が追加で合成するタッチ由来マウス入力は、TouchInput の変換と
	// 二重に届いたり、長押しで開いたメニューを指を離した瞬間に閉じたりする。
	if (!dispatchingTouchMouseEvent_)
	{
		if (IsTouchMouseEvent(event)) return SDL_APP_CONTINUE;
		const Uint64 now = SDL_GetTicks();
		const bool recentTouch =
			touchGestureActive_ || (now >= lastTouchEventTicks_ && now - lastTouchEventTicks_ <= touchMouseSuppressMs);
		if (recentTouch && lastTouchPoint_ && renderer)
		{
			SDL3::Point point;
			SDL_WindowID windowID = 0;
			if (MouseEventPoint(event, point, windowID))
			{
				SDL_Event converted = event;
				if (renderer->ConvertEventToRenderCoordinates(&converted) &&
					MouseEventPoint(converted, point, windowID) && windowID == touchWindowID_)
				{
					const int dx = point.point.x - lastTouchPoint_->point.x;
					const int dy = point.point.y - lastTouchPoint_->point.y;
					if (dx * dx + dy * dy <= touchMouseSlopPx * touchMouseSlopPx) return SDL_APP_CONTINUE;
				}
			}
		}
	}

	// ゲームパッドの抜き差しはモーダル表示中でも追従させる。
	if (event.type == SDL_EVENT_GAMEPAD_ADDED)
	{
		OpenGamepad(event.gdevice.which);
		return SDL_APP_CONTINUE;
	}
	if (event.type == SDL_EVENT_GAMEPAD_REMOVED)
	{
		CloseGamepad(event.gdevice.which);
		return SDL_APP_CONTINUE;
	}

	// 指イベントは一度そのまま受け取り、既存のマウス処理へ翻訳して再投入する。
	// タップ / 長押し / ドラッグの解釈は TouchInput に閉じ込める。
	if (event.type == SDL_EVENT_FINGER_DOWN || event.type == SDL_EVENT_FINGER_MOTION ||
		event.type == SDL_EVENT_FINGER_UP || event.type == SDL_EVENT_FINGER_CANCELED)
	{
		// touchGestureActive_ は指が触れている間だけ true。UP/CANCEL ではここで落とすが、
		// 直後に届く OS/SDL 合成マウスは lastTouchEventTicks_ の時間窓 + 近傍判定で抑制する。
		if (event.type == SDL_EVENT_FINGER_DOWN) touchGestureActive_ = true;
		else if (event.type == SDL_EVENT_FINGER_UP || event.type == SDL_EVENT_FINGER_CANCELED)
			touchGestureActive_ = false;
		touchWindowID_ = event.tfinger.windowID;
		lastTouchEventTicks_ = SDL_GetTicks();
		if (renderer)
		{
			SDL_Event converted = event;
			if (renderer->ConvertEventToRenderCoordinates(&converted))
				lastTouchPoint_ = ui::ToPoint(converted.tfinger.x, converted.tfinger.y);
		}

		// キャンセル時は進行中のドラッグを成立させない。
		if (event.type == SDL_EVENT_FINGER_CANCELED)
		{
			fileDrop_.Cancel();
			tabDrag_.Cancel();
		}
		if (touch_ && renderer) touch_->HandleEvent(event, *renderer);
		return SDL_APP_CONTINUE;
	}

	// コントローラーによるマウスエミュレーション
	// カーソル移動はイベントで移動させるとカクカクになるのでIterateでやる
	// スティックを固定した状態だと新たなイベントが来ない問題とXとYが別々に来る問題がある
	if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_UP)
		if (event.gbutton.button == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER ||
			event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER ||
			event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_STICK)
		{
			const auto mouse = SDL3::SDL::GetMouseState();
			const Uint8 button = event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_STICK      ? SDL_BUTTON_MIDDLE
								 : event.gbutton.button == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER ? SDL_BUTTON_RIGHT
																							 : SDL_BUTTON_LEFT;
			const auto point = ui::ToPoint(mouse.x, mouse.y);
			Uint8 clicks = 1;
			if (button == SDL_BUTTON_LEFT)
			{
				if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN)
				{
					const Uint64 now = SDL_GetTicks();
					const int dx = point.point.x - gamepadLeftClick_.lastClickPoint.point.x;
					const int dy = point.point.y - gamepadLeftClick_.lastClickPoint.point.y;
					const bool near = dx * dx + dy * dy <= gamepadClickSlopPx * gamepadClickSlopPx;
					if (gamepadLeftClick_.hasLastClick && gamepadLeftClick_.gamepad == event.gbutton.which &&
						now >= gamepadLeftClick_.lastClickTicks &&
						now - gamepadLeftClick_.lastClickTicks <= gamepadDoubleClickMs && near)
					{
						gamepadLeftClick_.hasLastClick = false;
						gamepadLeftClick_.clicks = 2;
					}
					else
					{
						gamepadLeftClick_.hasLastClick = true;
						gamepadLeftClick_.gamepad = event.gbutton.which;
						gamepadLeftClick_.lastClickTicks = now;
						gamepadLeftClick_.lastClickPoint = point;
						gamepadLeftClick_.clicks = 1;
					}
				}
				clicks = gamepadLeftClick_.clicks;
			}
			SDL_Event buttonEvent{};
			buttonEvent.type =
				event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
			buttonEvent.button.windowID = window->GetID();
			buttonEvent.button.button = button;
			buttonEvent.button.down = event.gbutton.down;
			buttonEvent.button.clicks = clicks;
			buttonEvent.button.x = mouse.x;
			buttonEvent.button.y = mouse.y;
			return HandleEvent(buttonEvent);
		}

	// モーダルダイアログ表示中は最優先で入力を受け付ける
	if (dialog_.HandleEvent(event))
	{
		SyncTextInput();
		return SDL_APP_CONTINUE;
	}
	if (event.type == SDL_EVENT_QUIT)
	{
		// 確認ダイアログ中表示の終了要求は無視し、回答を待つ。
		if (dialog_.IsOpen()) return SDL_APP_CONTINUE;
		if (quitConfirmed_) return SDL_APP_SUCCESS;
		contextMenu_.Close();
		RequestQuit();
		return SDL_APP_CONTINUE;
	}
	// メニュー表示中は下のUIへイベントを渡さない
	if (contextMenu_.HandleEvent(event)) return SDL_APP_CONTINUE;

	switch (event.type)
	{
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
	case SDL_EVENT_MOUSE_WHEEL: {
		const auto point = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN
							   ? ui::ToPoint(event.button.x, event.button.y)
							   : ui::ToPoint(event.wheel.mouse_x, event.wheel.mouse_y);

		if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN)
		{
			fileDrop_.Cancel();
			tabDrag_.Cancel();
		}

		const auto layout = CurrentLayout();
		if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT &&
			layout.IsOnDivider(point))
		{
			resizingBottom_ = true;
			dividerHovered_ = true;
			ApplyCursor();
			ResizeBottomTo(point.point.y);
			return SDL_APP_CONTINUE;
		}

		for (const auto id : {PanelId::Left, PanelId::Right, PanelId::Bottom})
		{
			if (!layout.PanelArea(id).PointInRect(point)) continue;
			SetFocus(id);
			const auto hit = layout.TabIndexAt(At(id), id, point);
			constexpr int scrollStep = AppLayout::tabMinWidth + AppLayout::tabBarInset;

			// 端の矢印はどのボタンでもスクロールとして扱う（タッチのタップにも効く）。
			if (hit.onBar && (hit.scrollLeft || hit.scrollRight))
			{
				ScrollTabBar(id, hit.scrollRight ? scrollStep : -scrollStep);
				return SDL_APP_CONTINUE;
			}
			if (event.type == SDL_EVENT_MOUSE_WHEEL)
			{
				if (hit.onBar)
				{
					ScrollTabBar(id, AppLayout::TabWheelPixels(event, scrollStep));
					return SDL_APP_CONTINUE;
				}
			}
			if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_MIDDLE)
			{
				if (hit.onBar)
				{
					if (hit.tab) RequestCloseTab(id, *hit.tab);
					else
					{
						const auto dir = actions_.CurrentDirectory(id);
						if (id == PanelId::Bottom || At(id).Current().IsCommandPrompt())
							At(id).OpenCommandPromptTab(dir);
						else At(id).OpenDirectoryInNewTab(dir);
						SyncTextInput();
					}
					return SDL_APP_CONTINUE;
				}
			}
			if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_LEFT)
			{
				if (hit.onBar)
				{
					if (hit.scrollBar)
					{
						auto &p = At(id);
						const auto panelArea = layout.PanelArea(id);
						const auto sb = layout.TabScrollLayout(p, panelArea);
						if (const auto scroll = ScrollBar::ScrollFromClickX(sb, point.point.x))
						{
							p.SetTabScroll(*scroll);
							SyncTabScroll(id, p, layout, panelArea); // clamp + sync
							tabScrollSync_[ToIndex(id)] = {true,
														   focused == id,
														   p.FocusedIndex(),
														   p.Tabs().size(),
														   layout.TabBarArea(panelArea).rect.w,
														   layout.TabStripWidth(p)};
						}
						// クリック移動のみ（ドラッグ開始しない）
						return SDL_APP_CONTINUE;
					}
					if (hit.tab)
					{
						if (tabDrag_.Begin(panel, id, point, layout, [this, &layout](PanelId panelId) {
								SyncTabScroll(panelId, At(panelId), layout, layout.PanelArea(panelId));
							}))
							SyncTextInput();
					}
					return SDL_APP_CONTINUE;
				}
			}
			break;
		}

		const bool rightClick = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && event.button.button == SDL_BUTTON_RIGHT;
		if (rightClick)
		{
			const auto hit = layout.TabIndexAt(At(focused), focused, point);
			if (hit.onBar) // タブバー上（タブ上または空き領域）
			{
				menu_.ShowTabMenu(focused, hit.tab, point);
				return SDL_APP_CONTINUE;
			}
		}

		std::optional<std::string> outputLine;
		if (rightClick && At(focused).Current().IsCommandPrompt())
		{
			const auto contentArea = layout.ContentArea(layout.PanelArea(focused));
			outputLine = At(focused).Current().PromptContent().OutputLineAt(point, contentArea, font.get());
		}
		const bool handled = DispatchToFocused(event);
		if (rightClick && !handled) menu_.ShowPanelMenu(focused, point, std::move(outputLine));
		return SDL_APP_CONTINUE;
	}
	case SDL_EVENT_MOUSE_BUTTON_UP:
		if (event.button.button == SDL_BUTTON_LEFT && (tabDrag_.IsActive() || tabDrag_.IsArmed()))
		{
			const auto result =
				tabDrag_.Finish(panel, ui::ToPoint(event.button.x, event.button.y), CurrentLayout(),
								[this](PanelId id, const Tab &closed) { return MakeFallbackTab(id, closed); });
			if (result.focusChanged) SetFocus(result.focusPanel);
			if (result.changed) SyncTextInput();
			if (result.consumed) return SDL_APP_CONTINUE;
		}
		if (event.button.button == SDL_BUTTON_LEFT && fileDrop_.IsActive())
		{
			const auto action = fileDrop_.Finish(ui::ToPoint(event.button.x, event.button.y), CurrentLayout(), panel,
												 font.get(), SDL_GetModState());
			ApplyFileDropAction(action);
			return SDL_APP_CONTINUE;
		}
		if (event.button.button == SDL_BUTTON_LEFT) fileDrop_.Cancel();
		if (resizingBottom_ && event.button.button == SDL_BUTTON_LEFT)
		{
			resizingBottom_ = false;
			dividerHovered_ = CurrentLayout().IsOnDivider(ui::ToPoint(event.button.x, event.button.y));
			ApplyCursor();
			return SDL_APP_CONTINUE;
		}
		DispatchToFocused(event);
		return SDL_APP_CONTINUE;
	case SDL_EVENT_MOUSE_MOTION: {
		const auto point = ui::ToPoint(event.motion.x, event.motion.y);
		if (resizingBottom_)
		{
			ResizeBottomTo(point.point.y);
			return SDL_APP_CONTINUE;
		}
		if (fileDrop_.IsArmed() || fileDrop_.IsActive())
		{
			if (fileDrop_.Update(point, CurrentLayout(), panel, font.get(), dragThreshold)) return SDL_APP_CONTINUE;
		}
		if (tabDrag_.IsArmed() || tabDrag_.IsActive())
		{
			const bool wasActive = tabDrag_.IsActive();
			if (tabDrag_.Update(panel, point, CurrentLayout(), dragThreshold))
			{
				if (!wasActive && tabDrag_.IsActive()) SetFocus(tabDrag_.SourcePanel());
				return SDL_APP_CONTINUE;
			}
		}
		UpdateDividerHover(point);
		DispatchToFocused(event); // エディタのドラッグ選択用
		return SDL_APP_CONTINUE;
	}
	case SDL_EVENT_WINDOW_MOUSE_LEAVE:
		fileDrop_.Cancel();
		tabDrag_.Cancel();
		if (!resizingBottom_) dividerHovered_ = false;
		ApplyCursor();
		return SDL_APP_CONTINUE;
	case SDL_EVENT_WINDOW_FOCUS_LOST:
		fileDrop_.Cancel();
		tabDrag_.Cancel();
		if (touch_) touch_->Cancel();
		touchGestureActive_ = false;
		lastTouchPoint_.reset();
		gamepadButtonRepeats_.clear();
		resizingBottom_ = false;
		dividerHovered_ = false;
		ApplyCursor();
		return SDL_APP_CONTINUE;
	case SDL_EVENT_TEXT_INPUT:
		if (At(focused).Current().AcceptsTextInput()) DispatchToFocused(event);
		return SDL_APP_CONTINUE;
	case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
		if (dialog_.IsOpen() || contextMenu_.IsOpen()) return SDL_APP_CONTINUE;
		constexpr float deadzone = 8000.0f;
		const float value = static_cast<float>(event.gaxis.value);
		if (event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHTY || event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHTX)
		{
			if (value >= -deadzone && value <= deadzone) return SDL_APP_CONTINUE;
			const float scroll = value / 32768.0f;
			const auto mouse = SDL3::SDL::GetMouseState();
			SDL_Event wheelEvent{};
			wheelEvent.type = SDL_EVENT_MOUSE_WHEEL;
			wheelEvent.wheel.windowID = window->GetID();
			if (event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHTY)
			{
				wheelEvent.wheel.x = 0;
				wheelEvent.wheel.y = -scroll;
				wheelEvent.wheel.integer_x = 0;
				wheelEvent.wheel.integer_y = -static_cast<int>(scroll * 3);
			}
			else
			{
				wheelEvent.wheel.x = scroll;
				wheelEvent.wheel.y = 0;
				wheelEvent.wheel.integer_x = static_cast<int>(scroll * 3);
				wheelEvent.wheel.integer_y = 0;
			}
			wheelEvent.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
			wheelEvent.wheel.mouse_x = mouse.x;
			wheelEvent.wheel.mouse_y = mouse.y;
			HandleEvent(wheelEvent);
			return SDL_APP_CONTINUE;
		}
		if (event.gaxis.axis != SDL_GAMEPAD_AXIS_LEFT_TRIGGER && event.gaxis.axis != SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)
			return SDL_APP_CONTINUE;

		const auto state = std::find_if(gamepadTriggerStates_.begin(), gamepadTriggerStates_.end(),
										[&](const auto &candidate) { return candidate.id == event.gaxis.which; });
		if (state == gamepadTriggerStates_.end()) return SDL_APP_CONTINUE;
		constexpr Sint16 triggerThreshold = 16000;
		bool &pressed = event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? state->leftPressed : state->rightPressed;
		const bool isPressed = event.gaxis.value >= triggerThreshold;
		if (!isPressed)
		{
			pressed = false;
			return SDL_APP_CONTINUE;
		}
		if (pressed) return SDL_APP_CONTINUE;
		pressed = true;

		PerformAction(event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? Action::PreviousTab : Action::NextTab);
		return SDL_APP_CONTINUE;
	}
	case SDL_EVENT_GAMEPAD_BUTTON_UP:
		std::erase_if(gamepadButtonRepeats_, [&](const auto &state) {
			return state.id == event.gbutton.which && state.button == event.gbutton.button;
		});
		return SDL_APP_CONTINUE;
	case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
		// ダイアログやメニュー表示中は、ゲームパッドで背後のUIを誤操作しないようにする。
		if (dialog_.IsOpen() || contextMenu_.IsOpen()) return SDL_APP_CONTINUE;
		if (const auto action = ResolveGamepadAction(event.gbutton, At(focused).Current().Context()))
		{
			PerformAction(*action);
			if (AppActions::RepeatsSafely(*action))
			{
				const Uint64 now = SDL_GetTicks();
				std::erase_if(gamepadButtonRepeats_, [&](const auto &state) {
					return state.id == event.gbutton.which && state.button == event.gbutton.button;
				});
				gamepadButtonRepeats_.push_back({event.gbutton.which,
												 static_cast<SDL_GamepadButton>(event.gbutton.button), *action,
												 now + gamepadRepeatDelayMs});
			}
		}
		return SDL_APP_CONTINUE;
	case SDL_EVENT_KEY_DOWN:
		if (event.key.key == SDLK_ESCAPE &&
			(fileDrop_.IsArmed() || fileDrop_.IsActive() || tabDrag_.IsArmed() || tabDrag_.IsActive()))
		{
			fileDrop_.Cancel();
			tabDrag_.Cancel();
			if (touch_) touch_->Cancel();
			return SDL_APP_CONTINUE;
		}
		// 入力デバイスごとの違いは入力マップだけに閉じ込める。
		// ここから先はキーボードかどうかを意識せず、Action だけを実行する。
		if (const auto action = ResolveKeyAction(event.key, At(focused).Current().Context()))
		{
			if (event.key.repeat && !AppActions::RepeatsSafely(*action)) return SDL_APP_CONTINUE;
			if (PerformAction(*action)) return SDL_APP_CONTINUE;
		}
		DispatchToFocused(event);
		return SDL_APP_CONTINUE;
	default: return SDL_APP_CONTINUE;
	}
}

SDL_AppResult App::Iterate()
{
	if (quitConfirmed_) return SDL_APP_SUCCESS;
	AdvanceTransfer();
	// 長押しはイベントではなく時間で決まるため、毎フレーム経過を見る。
	if (touch_) touch_->Update();
	const auto now = SDL_GetTicks();
	if (session_.ConsumeAutosaveTick(now, config::Current().sessionAutoSave,
									 static_cast<Uint64>(config::Current().sessionAutoSaveIntervalMs)))
		SaveSession(false, true);
	for (auto &repeat : gamepadButtonRepeats_)
	{
		if (now < repeat.nextRepeatTicks) continue;
		if (dialog_.IsOpen() || contextMenu_.IsOpen())
		{
			repeat.nextRepeatTicks = now + gamepadRepeatIntervalMs;
			continue;
		}
		PerformAction(repeat.action);
		repeat.nextRepeatTicks = now + gamepadRepeatIntervalMs;
	}
	for (const auto &pad : gamepads_)
	{
		auto axis_x = pad->GetAxis(SDL_GAMEPAD_AXIS_LEFTX);
		auto axis_y = pad->GetAxis(SDL_GAMEPAD_AXIS_LEFTY);
		const auto mouse = SDL3::SDL::GetMouseState();
		const auto deadzone = 8000;
		if (axis_x < -deadzone || axis_x > deadzone || axis_y < -deadzone || axis_y > deadzone)
		{
			const float maxStep = 8.0f * config::Current().gamepadMouseSensitivity;
			const float delta = std::min(static_cast<float>(now - previousTicks_), 100.0f);
			const float frame = delta / 16.0f;
			const float stepX = axis_x / 32768.0f * maxStep * frame;
			const float stepY = axis_y / 32768.0f * maxStep * frame;
			window->WarpMouse(mouse.x + stepX, mouse.y + stepY);
		}
	}
	// 表示中のタブだけでなく全コマンドプロンプトの出力を回収する。
	// 将来タブに属さないバックグラウンドジョブを追加する場合も、ここでまとめて Pump する。
	for (const auto id : {PanelId::Left, PanelId::Right, PanelId::Bottom})
		for (auto &tab : At(id).Tabs()) tab.Pump();
	SyncTextInput();
	renderer->Clear(Theme::BackGround);
	const auto layout = CurrentLayout();
	for (const auto id : {PanelId::Left, PanelId::Right, PanelId::Bottom})
	{
		if (!layout.IsVisible(id)) continue;
		const auto area = layout.PanelArea(id);
		auto &p = At(id);
		DrawTabs(*renderer, id, area, focused == id, layout);
		auto &tab = p.Current();
		const auto contentArea = layout.ContentArea(area);
		tab.UpdateLayout(contentArea, font.get());
		auto clip = renderer->EnterClip(contentArea);
		tab.Draw(*renderer, contentArea, font.get(), textRenderer_, focused == id);
	}
	if (!layout.IsMaximized())
	{
		// 上下パネルの境界。ドラッグ中・ホバー中は色を変えて操作位置を示す。
		renderer->SetDrawColor((resizingBottom_ || dividerHovered_) ? Theme::FocusedText : Theme::DisabledText);
		renderer->FillRect(SDL3::Rect{layout.viewport.rect.x, layout.DividerY() - 1, layout.viewport.rect.w, 1});
	}
	DrawPanelBorders(*renderer, layout);
	fileDrop_.Draw(*renderer);
	DrawTabDrag(*renderer, layout);
	contextMenu_.Draw(*renderer, font.get(), textRenderer_);
	dialog_.Draw(*renderer, font.get(), textRenderer_, layout.viewport); // 常に最前面
	renderer->Present();
	previousTicks_ = now;
	return SDL_APP_CONTINUE;
}
