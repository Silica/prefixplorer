#include "image_preview.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "file_kind.h"
#include "path_util.h"
#include "settings.h"
#include "theme.h"

SDL3::FRect ImagePreview::ImageRect() const
{ return {0.0f, 0.0f, ui::ToFloat(imageWidth_) * scale_, ui::ToFloat(imageHeight_) * scale_}; }

ImagePreview::Metrics ImagePreview::GetMetrics(const SDL3::Rect &area, SDL3::TTF::Font *font) const
{
	const auto &cfg = config::Current();
	const int line = config::LineHeight(font, cfg.statusPadding, cfg.statusMinHeight, cfg.statusFallbackHeight);
	const int statusHeight = std::min(area.rect.h, line);
	return {statusHeight, {area.rect.x, area.rect.y, area.rect.w, std::max(0, area.rect.h - statusHeight)}};
}

float ImagePreview::FitScale(const SDL3::FRect &view) const
{
	const auto image = ImageRect();
	if (image.rect.w <= 0.0f || image.rect.h <= 0.0f || view.rect.w <= 0.0f || view.rect.h <= 0.0f) return 1.0f;
	return std::min(view.rect.w / image.rect.w, view.rect.h / image.rect.h);
}

void ImagePreview::ClampOffset(const SDL3::FRect &view)
{
	const auto image = ImageRect();
	if (image.rect.w <= view.rect.w) offsetX_ = (view.rect.w - image.rect.w) / 2.0f;
	else offsetX_ = std::clamp(offsetX_, view.rect.w - image.rect.w, 0.0f);
	if (image.rect.h <= view.rect.h) offsetY_ = (view.rect.h - image.rect.h) / 2.0f;
	else offsetY_ = std::clamp(offsetY_, view.rect.h - image.rect.h, 0.0f);
}

void ImagePreview::ApplyFit(const SDL3::FRect &view)
{
	fitToWindow_ = true;
	scale_ = FitScale(view);
	ClampOffset(view);
}

void ImagePreview::ZoomAt(float factor, float localX, float localY, const SDL3::FRect &view)
{
	const float next = std::clamp(scale_ * factor, minScale, maxScale);
	if (next == scale_) return;
	const float ratio = next / scale_;
	offsetX_ = localX - (localX - offsetX_) * ratio;
	offsetY_ = localY - (localY - offsetY_) * ratio;
	scale_ = next;
	fitToWindow_ = false;
	ClampOffset(view);
}

void ImagePreview::UpdateForView(const SDL3::Rect &view)
{
	const bool resized = view.rect.w != lastView_.rect.w || view.rect.h != lastView_.rect.h;
	lastView_ = view;
	if (!resized) return;
	if (fitToWindow_) ApplyFit(ViewF());
	else ClampOffset(ViewF());
}

void ImagePreview::EnsureTexture(SDL3::Renderer &renderer)
{
	if (texture_ || !surface_) return;
	texture_ = std::make_unique<SDL3::Texture>(renderer, *surface_);
	if (!*texture_)
	{
		error_ = "テクスチャを作成できません: " + SDL3::SDL::GetError();
		texture_.reset();
		return;
	}
	texture_->SetScaleMode(SDL_SCALEMODE_LINEAR);
	texture_->SetBlendMode(SDL3::BlendMode::Blend); // 透過 PNG も背景を透かして表示する
	surface_.reset();
}

ScrollBar::Layout ImagePreview::VScrollLayout() const
{
	const auto view = lastView_;
	const auto image = ImageRect();
	const int total = std::max(0, static_cast<int>(std::lround(image.rect.h)));
	const int visible = std::max(0, view.rect.h);
	const int maxScroll = std::max(0, total - visible);
	const int scroll = maxScroll <= 0 ? 0 : static_cast<int>(std::lround(-offsetY_));
	return ScrollBar::Vertical(view, ui::ToCount(total), ui::ToCount(visible),
							   ui::ToCount(std::clamp(scroll, 0, maxScroll)));
}

ScrollBar::Layout ImagePreview::HScrollLayout() const
{
	const auto view = lastView_;
	const auto image = ImageRect();
	const int total = std::max(0, static_cast<int>(std::lround(image.rect.w)));
	const int visible = std::max(0, view.rect.w);
	const int maxScroll = std::max(0, total - visible);
	const int scroll = maxScroll <= 0 ? 0 : static_cast<int>(std::lround(-offsetX_));
	return ScrollBar::Horizontal(view, total, visible, std::clamp(scroll, 0, maxScroll));
}

bool ImagePreview::HandleScrollBarEvent(const SDL_Event &event, EventResult &result)
{
	const auto v = VScrollLayout();
	const auto h = HScrollLayout();
	switch (event.type)
	{
	case SDL_EVENT_MOUSE_BUTTON_DOWN: {
		if (event.button.button != SDL_BUTTON_LEFT) return false;
		const auto point = ui::ToPoint(event.button.x, event.button.y);
		if (v.visible && v.track.PointInRect(point))
		{
			draggingVScroll_ = true;
			if (const auto scroll = ScrollBar::ScrollFromClickY(v, point.point.y))
				offsetY_ = -static_cast<float>(*scroll);
			ClampOffset(ViewF());
			fitToWindow_ = false;
			result.handled = true;
			return true;
		}
		if (h.visible && h.track.PointInRect(point))
		{
			draggingHScroll_ = true;
			if (const auto scroll = ScrollBar::ScrollFromClickX(h, point.point.x))
				offsetX_ = -static_cast<float>(*scroll);
			ClampOffset(ViewF());
			fitToWindow_ = false;
			result.handled = true;
			return true;
		}
		return false;
	}
	case SDL_EVENT_MOUSE_MOTION:
		if (draggingVScroll_)
		{
			if (const auto scroll = ScrollBar::ScrollFromClickY(v, ui::ToPixel(event.motion.y)))
				offsetY_ = -static_cast<float>(*scroll);
			ClampOffset(ViewF());
			result.handled = true;
			return true;
		}
		if (draggingHScroll_)
		{
			if (const auto scroll = ScrollBar::ScrollFromClickX(h, ui::ToPixel(event.motion.x)))
				offsetX_ = -static_cast<float>(*scroll);
			ClampOffset(ViewF());
			result.handled = true;
			return true;
		}
		return false;
	case SDL_EVENT_MOUSE_BUTTON_UP:
		if (event.button.button != SDL_BUTTON_LEFT) return false;
		if (draggingVScroll_ || draggingHScroll_)
		{
			draggingVScroll_ = false;
			draggingHScroll_ = false;
			result.handled = true;
			return true;
		}
		return false;
	default: return false;
	}
}

void ImagePreview::UpdateLayout(const SDL3::Rect &area, SDL3::TTF::Font *font)
{
	if (area.rect.w <= 0 || area.rect.h <= 0) return;
	UpdateForView(GetMetrics(area, font).view);
}

bool ImagePreview::IsSupported(const fs::path &path) { return IsImageFile(path); }

bool ImagePreview::PerformAction(Action action)
{
	switch (action)
	{
	case Action::ZoomIn: ZoomIn(); return true;
	case Action::ZoomOut: ZoomOut(); return true;
	case Action::ActualSize: ShowOriginalSize(); return true;
	case Action::FitToWindow: FitToWindow(); return true;
	case Action::ScrollLeft: Scroll(keyboardScroll, 0.0f); return true;
	case Action::ScrollRight: Scroll(-keyboardScroll, 0.0f); return true;
	case Action::ScrollUp: Scroll(0.0f, keyboardScroll); return true;
	case Action::ScrollDown: Scroll(0.0f, -keyboardScroll); return true;
	default: return false;
	}
}

bool ImagePreview::Open(const fs::path &path)
{
	path_ = path;
	surface_.reset();
	texture_.reset();
	imageWidth_ = 0;
	imageHeight_ = 0;
	scale_ = 1.0f;
	offsetX_ = 0.0f;
	offsetY_ = 0.0f;
	fitToWindow_ = true;
	dragging_ = false;
	lastView_ = {0, 0, 0, 0};
	error_.clear();

	surface_ = std::make_unique<SDL3::Surface>(ToUtf8(path));
	if (!*surface_)
	{
		error_ = "画像を読み込めません: " + SDL3::SDL::GetError();
		surface_.reset();
		return false;
	}
	imageWidth_ = surface_->GetWidth();
	imageHeight_ = surface_->GetHeight();
	if (imageWidth_ <= 0 || imageHeight_ <= 0)
	{
		error_ = "画像のサイズが不正です";
		surface_.reset();
		return false;
	}
	return true;
}

void ImagePreview::ZoomIn()
{
	const auto view = ViewF();
	ZoomAt(zoomStep, view.rect.w / 2.0f, view.rect.h / 2.0f, view);
}

void ImagePreview::ZoomOut()
{
	const auto view = ViewF();
	ZoomAt(1.0f / zoomStep, view.rect.w / 2.0f, view.rect.h / 2.0f, view);
}

void ImagePreview::ZoomBy(float factor, const SDL3::Point &point)
{
	if (imageWidth_ <= 0 || lastView_.rect.w <= 0 || lastView_.rect.h <= 0) return;
	const auto view = ViewF();
	ZoomAt(factor, ui::ToFloat(point.point.x) - view.rect.x, ui::ToFloat(point.point.y) - view.rect.y, view);
}

void ImagePreview::ShowOriginalSize()
{
	const auto view = ViewF();
	const float ratio = 1.0f / scale_;
	offsetX_ = view.rect.w / 2.0f - (view.rect.w / 2.0f - offsetX_) * ratio;
	offsetY_ = view.rect.h / 2.0f - (view.rect.h / 2.0f - offsetY_) * ratio;
	scale_ = 1.0f;
	fitToWindow_ = false;
	ClampOffset(view);
}

void ImagePreview::FitToWindow() { ApplyFit(ViewF()); }

void ImagePreview::Scroll(float dx, float dy)
{
	offsetX_ += dx;
	offsetY_ += dy;
	ClampOffset(ViewF());
}

ImagePreview::EventResult ImagePreview::HandleEvent(const SDL_Event &event, const SDL3::Rect &area,
													SDL3::TTF::Font *font)
{
	(void)area;
	(void)font;
	EventResult result;
	if (HandleScrollBarEvent(event, result)) return result;
	const auto view = lastView_;
	const auto viewF = view.ToFRect();
	switch (event.type)
	{
	case SDL_EVENT_MOUSE_WHEEL:
		if (!Contains(view, ui::ToPoint(event.wheel.mouse_x, event.wheel.mouse_y))) return result;
		if (event.wheel.y > 0.0f)
			ZoomAt(zoomStep, event.wheel.mouse_x - viewF.rect.x, event.wheel.mouse_y - viewF.rect.y, viewF);
		else if (event.wheel.y < 0.0f)
			ZoomAt(1.0f / zoomStep, event.wheel.mouse_x - viewF.rect.x, event.wheel.mouse_y - viewF.rect.y, viewF);
		else return result;
		result.handled = true;
		return result;
	case SDL_EVENT_MOUSE_BUTTON_DOWN:
		if (event.button.button != SDL_BUTTON_LEFT || !Contains(view, ui::ToPoint(event.button.x, event.button.y)))
			return result;
		dragging_ = true;
		result.handled = true;
		return result;
	case SDL_EVENT_MOUSE_MOTION:
		if (!dragging_) return result;
		Scroll(event.motion.xrel, event.motion.yrel);
		result.handled = true;
		return result;
	case SDL_EVENT_MOUSE_BUTTON_UP:
		if (!dragging_) return result;
		dragging_ = false;
		result.handled = true;
		return result;
	default: return result;
	}
}

void ImagePreview::Draw(SDL3::Renderer &renderer, SDL3::Rect area, SDL3::TTF::Font *textFont,
						TextRenderer &textRenderer, bool focused)
{
	(void)focused;
	if (area.rect.w <= 0 || area.rect.h <= 0) return;
	renderer.SetDrawColor(Theme::BackGround);
	renderer.FillRect(area);

	const auto metrics = GetMetrics(area, textFont);
	EnsureTexture(renderer);

	if (texture_ && metrics.view.rect.w > 0 && metrics.view.rect.h > 0)
	{
		auto clip = renderer.EnterClip(metrics.view);
		const auto image = ImageRect();
		renderer.RenderTextureWithDstRect(*texture_, SDL3::FRect{ui::ToFloat(metrics.view.rect.x) + offsetX_,
																 ui::ToFloat(metrics.view.rect.y) + offsetY_,
																 image.rect.w, image.rect.h});
	}

	const int statusY = area.rect.y + area.rect.h - metrics.statusHeight;
	renderer.SetDrawColor(Theme::FocusedTextBackGround);
	renderer.FillRect(SDL3::Rect{area.rect.x, statusY, area.rect.w, metrics.statusHeight});
	renderer.SetDrawColor(Theme::DisabledText);
	const float lineY = ui::ToFloat(statusY) + ui::halfPixel;
	renderer.Line({ui::ToFloat(area.rect.x), lineY}, {ui::ToFloat(area.rect.x + area.rect.w), lineY});

	std::string status;
	if (!error_.empty()) status = error_;
	else if (imageWidth_ <= 0) status = "画像がありません";
	else
	{
		status = ToUtf8(path_.filename()) + "  " + std::to_string(imageWidth_) + "x" + std::to_string(imageHeight_) +
				 "  " + std::to_string(std::lround(scale_ * percentFactor)) + "%";
		if (fitToWindow_) status += "  ウインドウに合わせる";
		else
		{
			const auto image = ImageRect();
			const auto view = metrics.view.ToFRect();
			if (image.rect.w > view.rect.w || image.rect.h > view.rect.h) status += "  ドラッグでスクロール";
		}
	}
	{
		auto clip = renderer.EnterClip(area);
		textRenderer.Draw(renderer, textFont, status, {area.rect.x + statusTextInsetX, statusY + statusTextInsetY},
						  error_.empty() ? Theme::Text : SDL3::Color::Red);
	}

	ScrollBar::Draw(renderer, VScrollLayout(), draggingVScroll_);
	ScrollBar::Draw(renderer, HScrollLayout(), draggingHScroll_);
}
