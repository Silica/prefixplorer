#pragma once

#include <algorithm>
#include <cstddef>
#include <limits>
#include <list>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

#include "SDL3-wrapper/SDL3.h"
#include "SDL3-wrapper/SDL3_ttf.h"

#include "settings.h"
#include "ui_types.h"

// テキストの幅計算を共通化する。フォントが無い場合はASCIIの幅で見積もる。
// 幅は整数ピクセル (SDL3::Rect と同じ単位)。
inline constexpr int asciiFallbackWidth = 8;
inline constexpr ui::Count bytesPerPixel = 4;

inline int TextWidth(SDL3::TTF::Font *font, std::string_view text)
{
	if (text.empty()) return 0;
	if (font && *font)
	{
		if (const auto measure = font->MeasureString(text)) return measure.width;
	}
	constexpr auto maxChars = static_cast<ui::Count>(std::numeric_limits<int>::max() / asciiFallbackWidth);
	return ui::ToDelta(std::min(text.size(), maxChars) * asciiFallbackWidth);
}

// テキスト描画を共通化する。
// 生成したテクスチャを再利用するため、アプリ全体で1つのインスタンスを共有する。
class TextRenderer
{
  public:
	// 設定が読み込まれる前の初期値。App 起動時に設定ファイルの値で上書きされる。
	static constexpr std::size_t defaultMaxEntries = config::defaultTextCacheEntries;
	static constexpr std::size_t defaultMaxBytes = config::defaultTextCacheBytes;

  private:
	struct Entry
	{
		std::unique_ptr<SDL3::Texture> texture;
		std::size_t bytes;
		std::list<std::string>::iterator lru;
	};

	std::unordered_map<std::string, Entry> cache_;
	std::list<std::string> lru_; // 先頭が最近使われた文字列
	std::size_t bytes_ = 0;
	std::size_t maxEntries_ = defaultMaxEntries;
	std::size_t maxBytes_ = defaultMaxBytes;
	// 上限 0 (キャッシュ無効) のときに、その場の描画にだけ使うテクスチャ。
	std::unique_ptr<SDL3::Texture> transient_;

	// 上限に 0 が指定されたらキャッシュしない。フォントは現状 1 種類のみを想定する。
	bool CacheDisabled() const { return maxEntries_ == 0 || maxBytes_ == 0; }

	static ui::Count TextureBytes(const SDL3::Texture &texture);

	// 追加する分のテクスチャが入る余地を作る。
	// 新規分は追い出さないので返したポインタは有効なまま。
	// 1枚がバイト上限を超える場合だけ、その1枚を残して上限を一時的に越える。
	void Evict(std::size_t incomingBytes);

	SDL3::Texture *Get(SDL3::Renderer &renderer, SDL3::TTF::Font &font, std::string_view text);

  public:
	// 設定ファイルから読み込んだ上限を反映する想定。呼び出し時点で上限まで間引く。
	void SetLimits(std::size_t entries, std::size_t bytes);
	void Clear();

	// 位置は整数ピクセルで受け取る。float への変換は SDL の描画 API 境界だけで行う。
	void Draw(SDL3::Renderer &renderer, SDL3::TTF::Font *font, std::string_view text, const SDL3::Point &at,
			  const SDL3::Color &color);
};
