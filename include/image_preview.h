#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "SDL3-wrapper/SDL3.h"
#include "SDL3-wrapper/SDL3_ttf.h"

#include "action.h"
#include "path_util.h"
#include "scrollbar.h"
#include "text_renderer.h"
#include "ui_types.h"

// SDL3 本体が読み込める BMP / PNG のプレビュー。
// 画像の読み込みは SDL3::Surface(path) (SDL_LoadSurface) に任せ、
// 拡大縮小 / 原寸 / ウインドウに合わせる / ドラッグによるスクロールを提供する。
//
// 表示領域・当たり判定は整数ピクセル (Rect / Point)、画像の拡大縮小とオフセットは
// float (FRect) で扱う。整数と float の行き来は ToFRect / ToFloat だけに限定する。
class ImagePreview
{
	struct Metrics
	{
		int statusHeight;
		SDL3::Rect view;
	};

	static constexpr float zoomStep = 1.25f;
	static constexpr float minScale = 0.05f;
	static constexpr float maxScale = 64.0f;
	static constexpr float keyboardScroll = 40.0f;
	static constexpr int statusTextInsetX = 6;
	static constexpr int statusTextInsetY = 3;
	static constexpr float percentFactor = 100.0f;

	fs::path path_;
	std::unique_ptr<SDL3::Surface> surface_; // 読み込み直後のみ保持し、テクスチャ作成後に解放する
	std::unique_ptr<SDL3::Texture> texture_;
	int imageWidth_ = 0;
	int imageHeight_ = 0;
	float scale_ = 1.0f;
	float offsetX_ = 0.0f; // 表示領域左上を基準にした画像左上の座標（float ピクセル）
	float offsetY_ = 0.0f;
	bool fitToWindow_ = true;
	bool dragging_ = false;
	bool draggingVScroll_ = false;
	bool draggingHScroll_ = false;
	SDL3::Rect lastView_{0, 0, 0, 0};
	std::string error_;

	static bool Contains(const SDL3::Rect &area, const SDL3::Point &point) { return area.PointInRect(point); }

	SDL3::FRect ViewF() const { return lastView_.ToFRect(); }

	// 拡大縮小後の画像の矩形。画像サイズ (SDL の int) から float への変換はここだけ。
	SDL3::FRect ImageRect() const;

	Metrics GetMetrics(const SDL3::Rect &area, SDL3::TTF::Font *font) const;

	float FitScale(const SDL3::FRect &view) const;
	void ClampOffset(const SDL3::FRect &view);
	void ApplyFit(const SDL3::FRect &view);

	// カーソル下（localX/localY）の画像上の点を動かさずに拡大縮小する。
	void ZoomAt(float factor, float localX, float localY, const SDL3::FRect &view);

	void UpdateForView(const SDL3::Rect &view);
	void EnsureTexture(SDL3::Renderer &renderer);

  public:
	// 表示領域の変化に合わせて拡大率とスクロール位置を更新する。
	// Draw はこの結果を読むだけにする。
	void UpdateLayout(const SDL3::Rect &area, SDL3::TTF::Font *font);

	struct EventResult
	{ bool handled = false; };

	ScrollBar::Layout VScrollLayout() const;
	ScrollBar::Layout HScrollLayout() const;
	bool HandleScrollBarEvent(const SDL_Event &event, EventResult &result);

	// 当面は SDL3 本体が直接読み込める拡張子だけを画像として扱う。
	static bool IsSupported(const fs::path &path);

	const fs::path &Path() const { return path_; }
	const std::string &Error() const { return error_; }
	float Scale() const { return scale_; }
	bool IsFitToWindow() const { return fitToWindow_; }

	// 入力デバイスに依存しない操作。
	bool PerformAction(Action action);

	bool Open(const fs::path &path);

	void ZoomIn();
	void ZoomOut();
	// ピンチなど連続量の拡大縮小。point は描画座標系の基準点（指の中点）。
	void ZoomBy(float factor, const SDL3::Point &point);
	void ShowOriginalSize();
	void FitToWindow();

	void Scroll(float dx, float dy);

	EventResult HandleEvent(const SDL_Event &event, const SDL3::Rect &area, SDL3::TTF::Font *font);

	void Draw(SDL3::Renderer &renderer, SDL3::Rect area, SDL3::TTF::Font *textFont, TextRenderer &textRenderer,
			  bool focused = true);
};
