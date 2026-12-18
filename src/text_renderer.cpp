#include "text_renderer.h"

#include <string>
#include <utility>

ui::Count TextRenderer::TextureBytes(const SDL3::Texture &texture)
{ return ui::ToCount(texture.GetWidth()) * ui::ToCount(texture.GetHeight()) * bytesPerPixel; }

void TextRenderer::Evict(std::size_t incomingBytes)
{
	while (!lru_.empty() && (cache_.size() >= maxEntries_ || bytes_ + incomingBytes > maxBytes_))
	{
		const auto oldest = lru_.back();
		const auto it = cache_.find(oldest);
		bytes_ -= it->second.bytes;
		cache_.erase(it);
		lru_.pop_back();
	}
}

SDL3::Texture *TextRenderer::Get(SDL3::Renderer &renderer, SDL3::TTF::Font &font, std::string_view text)
{
	if (text.empty()) return nullptr;
	if (CacheDisabled())
	{
		SDL3::Surface surface(font.RenderTextBlended(text, SDL3::Color::White));
		if (!surface) return nullptr;
		transient_ = std::make_unique<SDL3::Texture>(renderer, surface);
		if (!*transient_) return nullptr;
		transient_->SetBlendMode(SDL3::BlendMode::Blend);
		return transient_.get();
	}

	auto key = std::string(text);
	if (const auto it = cache_.find(key); it != cache_.end())
	{
		lru_.splice(lru_.begin(), lru_, it->second.lru);
		return it->second.texture.get();
	}

	SDL3::Surface surface(font.RenderTextBlended(text, SDL3::Color::White));
	if (!surface) return nullptr;
	auto texture = std::make_unique<SDL3::Texture>(renderer, surface);
	if (!*texture) return nullptr;
	texture->SetBlendMode(SDL3::BlendMode::Blend);

	const std::size_t bytes = TextureBytes(*texture);
	Evict(bytes);

	lru_.push_front(key);
	auto *result = texture.get();
	bytes_ += bytes;
	cache_.emplace(std::move(key), Entry{std::move(texture), bytes, lru_.begin()});
	return result;
}

void TextRenderer::SetLimits(std::size_t entries, std::size_t bytes)
{
	maxEntries_ = entries;
	maxBytes_ = bytes;
	if (CacheDisabled())
	{
		cache_.clear();
		lru_.clear();
		bytes_ = 0;
		transient_.reset();
		return;
	}
	Evict(0);
}

void TextRenderer::Clear()
{
	cache_.clear();
	lru_.clear();
	bytes_ = 0;
	transient_.reset();
}

void TextRenderer::Draw(SDL3::Renderer &renderer, SDL3::TTF::Font *font, std::string_view text, const SDL3::Point &at,
						const SDL3::Color &color)
{
	if (text.empty()) return;
	if (font && *font)
	{
		if (auto *texture = Get(renderer, *font, text))
		{
			texture->SetColorMod(color);
			auto [width, height] = texture->GetSize();
			renderer.RenderTextureWithDstRect(
				*texture, SDL3::FRect{ui::ToFloat(at.point.x), ui::ToFloat(at.point.y), width, height});
			return;
		}
	}
	// フォントが無い環境でもASCIIは表示できるようにする
	renderer.SetDrawColor(color);
	renderer.DebugText(ui::ToFloat(at.point.x), ui::ToFloat(at.point.y), std::string(text));
}
