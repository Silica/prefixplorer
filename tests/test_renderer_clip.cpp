#include <doctest/doctest.h>

#include <ostream>

#include "SDL3-wrapper/SDL3.h"

namespace
{
struct Rgba
{
	Uint8 r = 0;
	Uint8 g = 0;
	Uint8 b = 0;
	Uint8 a = 0;

	bool operator==(const Rgba &) const = default;
};

std::ostream &operator<<(std::ostream &os, const Rgba &c)
{
	return os << "(" << static_cast<int>(c.r) << ", " << static_cast<int>(c.g) << ", " << static_cast<int>(c.b)
	          << ", " << static_cast<int>(c.a) << ")";
}

constexpr Rgba Black{0, 0, 0, 255};
constexpr Rgba Red{255, 0, 0, 255};
constexpr Rgba Green{0, 255, 0, 255};
constexpr Rgba Blue{0, 0, 255, 255};

// 画面やウインドウを作らず、ソフトウェアレンダラーに描画してピクセルを読む。
struct TestRenderer
{
	SDL3::Surface surface;
	SDL3::Renderer renderer;

	TestRenderer(int width, int height)
	    : surface(width, height, SDL3::PixelFormat::ARGB8888),
	      renderer(SDL_CreateSoftwareRenderer(surface.get()))
	{
	}

	explicit operator bool() const { return static_cast<bool>(renderer); }
};

Rgba ReadPixel(SDL3::Renderer &renderer, int x, int y)
{
	SDL3::Surface pixels(renderer.ReadPixels());
	REQUIRE_MESSAGE(pixels, "SDL_RenderReadPixels failed: ", SDL_GetError());

	SDL_Color color{};
	REQUIRE(SDL_ReadSurfacePixel(pixels.get(), x, y, &color.r, &color.g, &color.b, &color.a));
	return {color.r, color.g, color.b, color.a};
}
} // namespace

TEST_CASE("Renderer::EnterClip: 矩形の外側には描画しない")
{
	TestRenderer target(32, 32);
	REQUIRE(target);
	auto &renderer = target.renderer;

	REQUIRE(renderer.Clear(SDL3::Color::Black));
	{
		auto clip = renderer.EnterClip(SDL3::Rect{8, 8, 16, 16});
		REQUIRE(renderer.SetDrawColor(SDL3::Color::Red));
		REQUIRE(renderer.FillRect(SDL3::Rect{0, 0, 32, 32}));
	}

	CHECK(ReadPixel(renderer, 4, 4) == Black);
	CHECK(ReadPixel(renderer, 8, 8) == Red);
	CHECK(ReadPixel(renderer, 23, 23) == Red);
	CHECK(ReadPixel(renderer, 24, 24) == Black);
}

TEST_CASE("Renderer::EnterClip: 以前のクリップを復元する")
{
	TestRenderer target(32, 32);
	REQUIRE(target);
	auto &renderer = target.renderer;

	REQUIRE(renderer.Clear(SDL3::Color::Black));
	REQUIRE(renderer.SetClipRect(SDL3::Rect{0, 0, 16, 16}));
	const auto outer = renderer.GetClipRect();
	REQUIRE(outer.has_value());

	{
		auto clip = renderer.EnterClip(SDL3::Rect{8, 8, 8, 8});
		const auto inner = renderer.GetClipRect();
		REQUIRE(inner.has_value());
		CHECK(*inner == SDL3::Rect{8, 8, 8, 8});
	}
	CHECK(renderer.GetClipRect() == outer);

	REQUIRE(renderer.SetDrawColor(SDL3::Color::Green));
	REQUIRE(renderer.FillRect(SDL3::Rect{0, 0, 32, 32}));
	CHECK(ReadPixel(renderer, 0, 0) == Green);
	CHECK(ReadPixel(renderer, 15, 15) == Green);
	CHECK(ReadPixel(renderer, 16, 16) == Black);
}

TEST_CASE("Renderer::EnterClip: 以前のクリップが無ければ解除する")
{
	TestRenderer target(16, 16);
	REQUIRE(target);
	auto &renderer = target.renderer;

	REQUIRE(renderer.Clear(SDL3::Color::Black));
	CHECK_FALSE(renderer.GetClipRect().has_value());
	{
		auto clip = renderer.EnterClip(SDL3::Rect{4, 4, 4, 4});
		CHECK(renderer.GetClipRect().has_value());
	}
	CHECK_FALSE(renderer.GetClipRect().has_value());

	REQUIRE(renderer.SetDrawColor(SDL3::Color::Blue));
	REQUIRE(renderer.FillRect(SDL3::Rect{0, 0, 16, 16}));
	CHECK(ReadPixel(renderer, 0, 0) == Blue);
	CHECK(ReadPixel(renderer, 15, 15) == Blue);
}

TEST_CASE("Renderer::EnterClip: 入れ子の内側だけで描画する")
{
	TestRenderer target(32, 32);
	REQUIRE(target);
	auto &renderer = target.renderer;

	REQUIRE(renderer.Clear(SDL3::Color::Black));
	{
		auto outer = renderer.EnterClip(SDL3::Rect{0, 0, 16, 16});
		{
			auto inner = renderer.EnterClip(SDL3::Rect{8, 8, 8, 8});
			REQUIRE(renderer.SetDrawColor(SDL3::Color::Red));
			REQUIRE(renderer.FillRect(SDL3::Rect{0, 0, 32, 32}));
		}
	}

	CHECK(ReadPixel(renderer, 4, 4) == Black);
	CHECK(ReadPixel(renderer, 8, 8) == Red);
	CHECK(ReadPixel(renderer, 15, 15) == Red);
	CHECK(ReadPixel(renderer, 16, 16) == Black);
	CHECK_FALSE(renderer.GetClipRect().has_value());
}
