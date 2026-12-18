#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <variant>

#include "action.h"
#include "command_prompt.h"
#include "filer.h"
#include "image_preview.h"
#include "text_editor.h"
#include "ui_types.h"

class Tab
{
  public:
	enum class Kind
	{
		Filer,
		TextEditor,
		ImagePreview,
		CommandPrompt,
	};

  private:
	std::string title;
	std::filesystem::path filePath_;
	std::variant<Filer, TextEditor, CommandPrompt, ImagePreview> content;

  public:
	// 内容ごとの操作要求。パネルやフォーカスは内容側に知らせない。
	struct EventResult
	{
		bool handled = false;
		std::optional<Filer::EventResult> filer;
		std::optional<CommandPrompt::EventResult> prompt;
	};

	Tab() = default;
	explicit Tab(std::string name) : title(std::move(name)) {}

	const std::string &Title() const { return title; }
	void SetTitle(std::string name) { title = std::move(name); }

	void UpdateLayout(const SDL3::Rect &area, SDL3::TTF::Font *font);
	void Draw(SDL3::Renderer &renderer, SDL3::Rect area, SDL3::TTF::Font *font, TextRenderer &textRenderer,
			  bool focused);
	EventResult HandleEvent(const SDL_Event &event, const SDL3::Rect &area, SDL3::TTF::Font *font);

	// 入力マップの解決に使うコンテキスト。検索バーなどがキーを占有している間は
	// 内容固有の Action を許可しない。
	ActionContext Context() const;

	// キーボード・タッチ・ゲームパッドから共通で呼ばれる操作。
	// パネルをまたぐ要求は EventResult として App へ返す。
	EventResult PerformAction(Action action);

	// テキスト入力 / インデント入力の要否も内容側の責務として公開する。
	bool AcceptsTextInput() const;
	bool UsesTabForIndent() const { return IsTextEditor(); }

	// 実行中コマンドの出力を回収する。表示していないタブも対象。
	void Pump();

	// 未保存変更の表示まで含めたタブ名。桁詰めはレイアウト側が行う。
	std::string Label(ui::Index index) const;

	bool IsFiler() const { return std::holds_alternative<Filer>(content); }
	bool IsTextEditor() const { return std::holds_alternative<TextEditor>(content); }
	bool IsCommandPrompt() const { return std::holds_alternative<CommandPrompt>(content); }
	bool IsImagePreview() const { return std::holds_alternative<ImagePreview>(content); }
	Kind Type() const;
	std::filesystem::path Path() const;
	Filer &FilerContent() { return std::get<Filer>(content); }
	const Filer &FilerContent() const { return std::get<Filer>(content); }
	TextEditor &EditorContent() { return std::get<TextEditor>(content); }
	const TextEditor &EditorContent() const { return std::get<TextEditor>(content); }
	CommandPrompt &PromptContent() { return std::get<CommandPrompt>(content); }
	const CommandPrompt &PromptContent() const { return std::get<CommandPrompt>(content); }
	ImagePreview &PreviewContent() { return std::get<ImagePreview>(content); }
	const ImagePreview &PreviewContent() const { return std::get<ImagePreview>(content); }
	Filer &Get() { return FilerContent(); }
	const Filer &Get() const { return FilerContent(); }

	// 読み込みに失敗した場合は false を返す。エディタ自体はエラーを保持し、
	// 読み込めていないファイルを保存することはできない。
	bool OpenFileInEditor(const std::filesystem::path &path, TextEncoding encoding = TextEncoding::Utf8(),
						  bool allowNew = false);
	bool OpenFileInPreview(const std::filesystem::path &path);

	static Tab CreateFileTab(const std::filesystem::path &path);
	// 画像や .bat でも必ずエディタで開く。edit コマンド用。
	static Tab CreateEditorTab(const std::filesystem::path &path, TextEncoding encoding);
	static Tab CreateCommandPromptTab(const std::filesystem::path &directory = {});
	static Tab CreateRestoredTab(Kind kind, const std::filesystem::path &path,
								 TextEncoding encoding = TextEncoding::Utf8());
	static std::string TitleFromPath(const std::filesystem::path &path);
};
