#pragma once

#include "SDL3-wrapper/SDL3.h"

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

// このアプリで使う値の意味を型ではっきりさせる。
// - 添字・行数・要素数 : ui::Index / ui::Count (= std::size_t)
// - 入力由来の相対量   : ui::Delta (= int)
// - レイアウト/当たり判定 : 整数ピクセル (SDL3::Rect / SDL3::Point)
// - float は SDL の描画 API と画像の変形だけに使い、変換はこのヘッダに閉じ込める。
// 各所で static_cast を散らす代わりに、意味のある境界だけを関数にしている。
namespace ui
{
using Index = std::size_t;
using Count = std::size_t;
using Delta = int;

// 1ピクセル幅の水平線をピクセル境界の中央に置くための補正。
inline constexpr float halfPixel = 0.5f;
inline constexpr float wheelRowsPerNotch = 3.0f;

// 符号付きの個数を要素数にする。負なら 0、表現できない大きさなら上限に丸める。
template <std::signed_integral T> constexpr Count ToCount(T value)
{
	if (value <= 0) return 0;
	if (std::cmp_greater(value, std::numeric_limits<Count>::max())) return std::numeric_limits<Count>::max();
	return static_cast<Count>(value);
}

// 使える高さと行の高さから行数を求める。領域が足りなければ 0 行。
constexpr Count CountRows(int height, int rowHeight)
{
	if (height <= 0 || rowHeight <= 0) return 0;
	return ToCount(height) / ToCount(rowHeight);
}

// SDL のイベント座標 (float ピクセル) を整数ピクセルの当たり判定へ。
constexpr int ToPixel(float coordinate) { return static_cast<int>(coordinate); }
constexpr SDL3::Point ToPoint(float x, float y) { return {ToPixel(x), ToPixel(y)}; }

// 整数ピクセルを SDL の描画座標 (float ピクセル) へ。描画境界でのみ使う。
constexpr float ToFloat(int pixel) { return static_cast<float>(pixel); }
constexpr SDL3::FPoint ToFPoint(const SDL3::Point &point) { return {ToFloat(point.point.x), ToFloat(point.point.y)}; }

// 行数などの要素数を相対量にする (ページ移動など)。桁が足りない場合は丸める。
constexpr Delta ToDelta(Count count)
{
	constexpr auto limit = static_cast<Count>(std::numeric_limits<Delta>::max());
	return static_cast<Delta>(std::min(count, limit));
}

// マウスホイールのイベントを「行数の相対量」にする。小数部は切り捨てる。
inline Delta WheelDelta(const SDL_Event &event)
{
	auto flipped = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1;

	return (event.wheel.integer_y ? -event.wheel.integer_y : -static_cast<int>(event.wheel.y * wheelRowsPerNotch)) *
		   flipped;
}

// 横方向のマウスホイールイベントを「列数の相対量」にする。
// 横スクロール（チルトホイール、トラックパッドの横スワイプ）で使う。
inline Delta WheelDeltaX(const SDL_Event &event)
{
	auto flipped = event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -1 : 1;
	return (event.wheel.integer_x ? event.wheel.integer_x : static_cast<int>(event.wheel.x * wheelRowsPerNotch)) *
		   flipped;
}

// 全体の行数と表示できる行数から、スクロール位置の上限を求める。
constexpr Index MaxScroll(Index total, Count visible)
{ return visible > 0 && total > visible ? total - visible : Index{0}; }

// スクロール位置が範囲外にならないようにする。
constexpr Index ClampScroll(Index scroll, Index total, Count visible)
{ return std::min(scroll, MaxScroll(total, visible)); }

// cursor が表示行に入るようにスクロール位置を動かす。
// visible == 0 のときは何もしない (呼び出し側の既存挙動を維持)。
constexpr Index EnsureVisible(Index scroll, Index cursor, Index total, Count visible)
{
	if (visible == 0) return scroll;
	if (cursor < scroll) return ClampScroll(cursor, total, visible);
	if (cursor - scroll >= visible) return ClampScroll(cursor - visible + 1, total, visible);
	return ClampScroll(scroll, total, visible);
}

// value + delta を [0, maxValue] に収める。
// 符号付きの入力と符号なしの添字が混ざるのは、この関数の中だけにする。
inline Index Shift(Index value, Delta delta, Index maxValue)
{
	if (delta > 0)
	{
		const auto amount = static_cast<Index>(delta);
		if (amount >= maxValue || value > maxValue - amount) return maxValue;
		return value + amount;
	}
	if (delta < 0)
	{
		// delta == INT_MIN でもオーバーフローさせない
		const auto amount = static_cast<Index>(-(static_cast<std::int64_t>(delta)));
		return amount >= value ? Index{0} : std::min(value - amount, maxValue);
	}
	return std::min(value, maxValue);
}
} // namespace ui
