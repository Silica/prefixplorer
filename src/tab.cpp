#include "tab.h"

#include <type_traits>
#include <utility>

#include "path_util.h"
#include "settings.h"

void Tab::UpdateLayout(const SDL3::Rect &area, SDL3::TTF::Font *font)
{
	std::visit([&](auto &item) { item.UpdateLayout(area, font); }, content);
}

void Tab::Draw(SDL3::Renderer &renderer, SDL3::Rect area, SDL3::TTF::Font *font, TextRenderer &textRenderer,
			   bool focused)
{
	std::visit([&](auto &item) { item.Draw(renderer, area, font, textRenderer, focused); }, content);
}

Tab::EventResult Tab::HandleEvent(const SDL_Event &event, const SDL3::Rect &area, SDL3::TTF::Font *font)
{
	EventResult result;
	std::visit(
		[&](auto &item) {
			using Content = std::decay_t<decltype(item)>;
			if constexpr (std::is_same_v<Content, Filer>)
			{
				result.filer = item.HandleEventWithResult(event, area, font);
				result.handled = result.filer->handled;
			}
			else if constexpr (std::is_same_v<Content, CommandPrompt>)
			{
				result.prompt = item.HandleEventWithResult(event, area, font);
				result.handled = result.prompt->handled;
			}
			else
			{
				result.handled = item.HandleEvent(event, area, font).handled;
			}
		},
		content);
	return result;
}

ActionContext Tab::Context() const
{
	if (IsFiler()) return FilerContent().FilterActive() ? ActionContext::FilerFilter : ActionContext::Filer;
	if (IsTextEditor()) return EditorContent().IsFinding() ? ActionContext::GlobalOnly : ActionContext::Editor;
	if (IsCommandPrompt()) return ActionContext::Prompt;
	if (IsImagePreview()) return ActionContext::Image;
	return ActionContext::Any;
}

Tab::EventResult Tab::PerformAction(Action action)
{
	EventResult result;
	std::visit(
		[&](auto &item) {
			using Content = std::decay_t<decltype(item)>;
			if constexpr (std::is_same_v<Content, Filer>)
			{
				result.filer = item.PerformAction(action);
				result.handled = result.filer->handled;
			}
			else
			{
				result.handled = item.PerformAction(action);
			}
		},
		content);
	return result;
}

bool Tab::AcceptsTextInput() const
{
	if (IsFiler()) return FilerContent().FilterActive();
	if (IsTextEditor()) return true;
	if (IsCommandPrompt()) return PromptContent().AcceptsTextInput();
	return false;
}

void Tab::Pump()
{
	if (auto *prompt = std::get_if<CommandPrompt>(&content)) prompt->Pump();
}

std::string Tab::Label(ui::Index index) const
{
	const auto decorate = [&](std::string label) {
		if (IsTextEditor() && EditorContent().IsModified()) return "* " + label;
		if (IsTextEditor()) return "\uf15c " + label;
		if (IsFiler()) return "\uf07b " + label;
		if (IsCommandPrompt()) return "\uf4b5 " + label;
		if (IsImagePreview()) return "\uf1c5 " + label;
		return label;
	};
	if (IsFiler())
	{
		const auto name = TitleFromPath(FilerContent().Model().current());
		if (!name.empty()) return decorate(name);
	}
	if (!title.empty()) return decorate(title);
	return "Tab " + std::to_string(index + 1);
}

bool Tab::OpenFileInEditor(const std::filesystem::path &path, TextEncoding encoding, bool allowNew)
{
	TextEditor editor;
	const bool opened = editor.Open(path, encoding, allowNew);
	filePath_ = path;
	title = TitleFromPath(path);
	content = std::move(editor);
	return opened;
}

bool Tab::OpenFileInPreview(const std::filesystem::path &path)
{
	ImagePreview preview;
	const bool opened = preview.Open(path);
	title = TitleFromPath(path);
	content = std::move(preview);
	return opened;
}

Tab Tab::CreateFileTab(const std::filesystem::path &path)
{
	Tab tab;
	// 開けなかった場合もエディタ / プレビューがエラーを表示できるようタブは作る。
	// エディタは読み込み成功時しか保存できないため、元ファイルは変更されない。
	if (ImagePreview::IsSupported(path)) tab.OpenFileInPreview(path);
	else tab.OpenFileInEditor(path, TextEncoding::Utf8());
	return tab;
}

Tab Tab::CreateEditorTab(const std::filesystem::path &path, TextEncoding encoding)
{
	Tab tab;
	tab.OpenFileInEditor(path, encoding, true);
	return tab;
}

Tab Tab::CreateCommandPromptTab(const std::filesystem::path &directory)
{
	Tab tab("コマンドプロンプト");
	tab.content = CommandPrompt{directory};
	return tab;
}

std::string Tab::TitleFromPath(const std::filesystem::path &path)
{
	auto name = ToUtf8(path.filename());
	if (!name.empty()) return name;
	auto text = ToUtf8(path);
	if (!text.empty() && text != "/")
	{
		while (text.size() > 1 && text.back() == '/') text.pop_back();
		const auto pos = text.find_last_of('/');
		if (pos != std::string::npos) return text.substr(pos + 1);
	}
	return text.empty() ? "/" : text;
}

Tab::Kind Tab::Type() const
{
	if (IsFiler()) return Kind::Filer;
	if (IsTextEditor()) return Kind::TextEditor;
	if (IsImagePreview()) return Kind::ImagePreview;
	return Kind::CommandPrompt;
}

std::filesystem::path Tab::Path() const
{
	if (IsFiler()) return FilerContent().Model().current();
	if (IsTextEditor()) return filePath_;
	if (IsImagePreview()) return PreviewContent().Path();
	return PromptContent().Directory();
}

Tab Tab::CreateRestoredTab(Kind kind, const std::filesystem::path &path, TextEncoding encoding)
{
	switch (kind)
	{
	case Kind::Filer: {
		Tab tab;
		tab.Get().Model().open(path);
		tab.SetTitle(TitleFromPath(tab.Get().Model().current()));
		return tab;
	}
	case Kind::TextEditor: {
		Tab tab;
		tab.OpenFileInEditor(path, encoding);
		return tab;
	}
	case Kind::ImagePreview: {
		Tab tab;
		tab.OpenFileInPreview(path);
		return tab;
	}
	case Kind::CommandPrompt: return CreateCommandPromptTab(path);
	}
	return Tab{};
}
