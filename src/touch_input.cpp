#include "touch_input.h"

#include <cmath>
#include <utility>

namespace
{
// 長押しとみなす時間。これを過ぎるまで動かなければ右クリックにする。
constexpr Uint64 holdMs = 500;
// タップ / 長押しの判定で許容する指の移動量。
constexpr int slopPx = 10;
// 2 回目のタップをダブルタップとみなす間隔。
constexpr Uint64 doubleTapMs = 300;
// 指を何ピクセル動かしたらホイール 1 行分にするか。
constexpr int scrollStepPx = 24;
// ピンチで拡大率を通知する最小の変化率。指の静止ノイズで拡大し続けるのを防ぐ。
constexpr float pinchEpsilon = 0.01f;
// 2 本指が近すぎるときは比率が暴れるので、この間隔までは拡大率を変えない。
constexpr float minPinchDistance = 16.0f;

// 2 本の指の間隔。
float Distance(const SDL3::Point &a, const SDL3::Point &b)
{
	const float dx = ui::ToFloat(a.point.x - b.point.x);
	const float dy = ui::ToFloat(a.point.y - b.point.y);
	return std::sqrt(dx * dx + dy * dy);
}
} // namespace

TouchInput::TouchInput(Emit emit, DragModeAt dragModeAt, Pinch pinch)
	: emit_(std::move(emit)), dragModeAt_(std::move(dragModeAt)), pinch_(std::move(pinch))
{
}

bool TouchInput::HandleEvent(const SDL_Event &event, SDL3::Renderer &renderer)
{
	switch (event.type)
	{
	case SDL_EVENT_FINGER_DOWN: {
		SDL_Event converted = event;
		if (!renderer.ConvertEventToRenderCoordinates(&converted)) return true;
		const auto point = ui::ToPoint(converted.tfinger.x, converted.tfinger.y);

		if (state_ == State::Idle)
		{
			state_ = State::Pending;
			finger_ = event.tfinger.fingerID;
			windowID_ = event.tfinger.windowID;
			start_ = last_ = point;
			startTicks_ = SDL_GetTicks();
			scrollAccumX_ = 0;
			scrollAccumY_ = 0;
			dragMode_ = dragModeAt_ ? dragModeAt_(start_) : DragMode::None;
			scrollSign_ = dragMode_ == DragMode::ScrollReversed ? -1 : 1;
			return true;
		}

		// 2 本目の指でピンチを始める。3 本目以降と、同じ指の重複は無視する。
		if (state_ == State::Pinching || event.tfinger.fingerID == finger_ || event.tfinger.fingerID == finger2_)
			return true;
		BeginPinch(event.tfinger.fingerID, point);
		return true;
	}
	case SDL_EVENT_FINGER_MOTION: {
		SDL_Event converted = event;
		if (!renderer.ConvertEventToRenderCoordinates(&converted)) return true;
		const auto point = ui::ToPoint(converted.tfinger.x, converted.tfinger.y);

		if (state_ == State::Pinching)
		{
			if (event.tfinger.fingerID == finger_ || event.tfinger.fingerID == finger2_)
				HandlePinchMotion(event.tfinger.fingerID, point);
			return true;
		}
		if (state_ == State::Idle || event.tfinger.fingerID != finger_) return true;
		HandleMotion(point);
		return true;
	}
	case SDL_EVENT_FINGER_UP: {
		SDL_Event converted = event;
		if (!renderer.ConvertEventToRenderCoordinates(&converted)) return true;
		const auto point = ui::ToPoint(converted.tfinger.x, converted.tfinger.y);

		if (state_ == State::Pinching)
		{
			// 片方の指が離れたらピンチ終了。残った指は、離れるまで動きを無視して追跡する。
			if (event.tfinger.fingerID == finger_)
			{
				finger_ = finger2_;
				last_ = last2_;
			}
			else if (event.tfinger.fingerID != finger2_) return true;
			finger2_ = 0;
			pinchLastDistance_ = 0.0f;
			state_ = State::Cancelled;
			return true;
		}
		if (state_ == State::Idle || event.tfinger.fingerID != finger_) return true;
		Finish(point);
		return true;
	}
	case SDL_EVENT_FINGER_CANCELED:
		if (state_ == State::Pinching)
		{
			if (event.tfinger.fingerID == finger_ || event.tfinger.fingerID == finger2_) Reset();
		}
		else if (state_ != State::Idle && event.tfinger.fingerID == finger_) { Cancel(); }
		return true;
	default: return false;
	}
}

void TouchInput::Update()
{
	if (state_ != State::Pending) return;
	const Uint64 now = SDL_GetTicks();
	if (now < startTicks_ || now - startTicks_ < holdMs) return;

	// 長押しは右クリックとして扱い、タブ / ファイラー行 / パネルの
	// コンテキストメニューを既存の経路で開く。
	hasLastTap_ = false;
	state_ = State::Held;
	EmitButton(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_RIGHT, start_, 1);
	EmitButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_RIGHT, start_, 1);
}

void TouchInput::Cancel()
{
	hasLastTap_ = false;
	if (state_ == State::Dragging)
	{
		EmitMotion(last_);
		EmitButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, last_, 1);
	}
	Reset();
}

void TouchInput::Reset()
{
	state_ = State::Idle;
	finger_ = 0;
	finger2_ = 0;
	windowID_ = 0;
	scrollAccumX_ = 0;
	scrollAccumY_ = 0;
	dragMode_ = DragMode::None;
	pinchLastDistance_ = 0.0f;
}

void TouchInput::HandleMotion(const SDL3::Point &point)
{
	const int dx = point.point.x - start_.point.x;
	const int dy = point.point.y - start_.point.y;
	const bool beyondSlop = dx * dx + dy * dy > slopPx * slopPx;

	switch (state_)
	{
	case State::Pending:
		if (!beyondSlop) return;
		hasLastTap_ = false;
		if (dragMode_ == DragMode::None)
		{
			state_ = State::Cancelled;
			return;
		}
		if (dragMode_ == DragMode::Scroll || dragMode_ == DragMode::ScrollReversed)
		{
			state_ = State::Scrolling;
			EmitScroll(point, point.point.x - last_.point.x, point.point.y - last_.point.y);
			last_ = point;
			return;
		}

		// ドラッグとして扱う場合も、押した瞬間ではなくここでマウスを押す。
		// タップのつもりで少し動いただけで DnD が始まるのを避けるため。
		state_ = State::Dragging;
		EmitButton(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, start_, 1);
		EmitMotion(point);
		last_ = point;
		return;
	case State::Scrolling:
		EmitScroll(point, point.point.x - last_.point.x, point.point.y - last_.point.y);
		last_ = point;
		return;
	case State::Dragging:
		EmitMotion(point);
		last_ = point;
		return;
	default: return;
	}
}

void TouchInput::BeginPinch(SDL_FingerID fingerID, const SDL3::Point &point)
{
	hasLastTap_ = false;
	// 1 本指のパンが始まっていたら、ピンチへ移る前にマウスを離しておく。
	// そのまま放っておくと、画像側がドラッグ中のまま残る。
	if (state_ == State::Dragging)
	{
		EmitMotion(last_);
		EmitButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, last_, 1);
	}

	finger2_ = fingerID;
	last2_ = point;
	pinchLastDistance_ = Distance(last_, last2_);
	state_ = State::Pinching;
}

void TouchInput::HandlePinchMotion(SDL_FingerID fingerID, const SDL3::Point &point)
{
	if (fingerID == finger_) last_ = point;
	else last2_ = point;

	const float distance = Distance(last_, last2_);
	if (distance <= 0.0f || pinchLastDistance_ <= 0.0f) return;
	if (distance < minPinchDistance || pinchLastDistance_ < minPinchDistance)
	{
		pinchLastDistance_ = distance;
		return;
	}

	const float factor = distance / pinchLastDistance_;
	if (std::fabs(factor - 1.0f) < pinchEpsilon) return;
	pinchLastDistance_ = distance;

	const SDL3::Point center{(last_.point.x + last2_.point.x) / 2, (last_.point.y + last2_.point.y) / 2};
	if (pinch_) pinch_(factor, center);
}

void TouchInput::Finish(const SDL3::Point &point)
{
	switch (state_)
	{
	case State::Pending: {
		const Uint64 now = SDL_GetTicks();
		const int clicks = TapClicks(point, now);
		EmitButton(SDL_EVENT_MOUSE_BUTTON_DOWN, SDL_BUTTON_LEFT, point, static_cast<Uint8>(clicks));
		EmitButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, point, static_cast<Uint8>(clicks));
		break;
	}
	case State::Dragging:
		EmitMotion(point);
		EmitButton(SDL_EVENT_MOUSE_BUTTON_UP, SDL_BUTTON_LEFT, point, 1);
		break;
	default: break;
	}
	Reset();
}

void TouchInput::EmitMotion(const SDL3::Point &point)
{
	SDL_Event event{};
	event.type = SDL_EVENT_MOUSE_MOTION;
	event.motion.windowID = windowID_;
	event.motion.which = SDL_TOUCH_MOUSEID;
	event.motion.state = state_ == State::Dragging ? SDL_BUTTON_LMASK : 0;
	event.motion.x = ui::ToFloat(point.point.x);
	event.motion.y = ui::ToFloat(point.point.y);
	if (emit_) emit_(event);
}

void TouchInput::EmitButton(SDL_EventType type, Uint8 button, const SDL3::Point &point, Uint8 clicks)
{
	SDL_Event event{};
	event.type = type;
	event.button.windowID = windowID_;
	event.button.which = SDL_TOUCH_MOUSEID;
	event.button.button = button;
	event.button.down = type == SDL_EVENT_MOUSE_BUTTON_DOWN;
	event.button.clicks = clicks;
	event.button.x = ui::ToFloat(point.point.x);
	event.button.y = ui::ToFloat(point.point.y);
	if (emit_) emit_(event);
}

void TouchInput::EmitScroll(const SDL3::Point &point, int deltaX, int deltaY)
{
	scrollAccumX_ += deltaX;
	scrollAccumY_ += deltaY;

	// 軸ごとに独立して積算する。斜めに動かしても縦横それぞれスクロールできる。
	const int stepsX = scrollAccumX_ / scrollStepPx;
	const int stepsY = scrollAccumY_ / scrollStepPx;
	scrollAccumX_ -= stepsX * scrollStepPx;
	scrollAccumY_ -= stepsY * scrollStepPx;
	if (stepsX == 0 && stepsY == 0) return;

	// 指を上へ動かす（deltaY < 0）と、ホイールを下へ回したのと同じ方向にする。
	// 横も同じ規則で、指を左へ動かすと右側を表示する。
	const int columns = -stepsX * scrollSign_;
	const int rows = stepsY * scrollSign_;

	SDL_Event event{};
	event.type = SDL_EVENT_MOUSE_WHEEL;
	event.wheel.windowID = windowID_;
	event.wheel.which = SDL_TOUCH_MOUSEID;
	event.wheel.x = static_cast<float>(columns);
	event.wheel.integer_x = columns;
	event.wheel.y = static_cast<float>(rows);
	event.wheel.integer_y = rows;
	event.wheel.direction = SDL_MOUSEWHEEL_NORMAL;
	event.wheel.mouse_x = ui::ToFloat(point.point.x);
	event.wheel.mouse_y = ui::ToFloat(point.point.y);
	if (emit_) emit_(event);
}

int TouchInput::TapClicks(const SDL3::Point &point, Uint64 now)
{
	const int dx = point.point.x - lastTapPoint_.point.x;
	const int dy = point.point.y - lastTapPoint_.point.y;
	const bool near = dx * dx + dy * dy <= slopPx * slopPx;
	if (hasLastTap_ && now >= lastTapTicks_ && now - lastTapTicks_ <= doubleTapMs && near)
	{
		// 3 回目以降は新しいタップとして数え直す。
		hasLastTap_ = false;
		return 2;
	}

	hasLastTap_ = true;
	lastTapTicks_ = now;
	lastTapPoint_ = point;
	return 1;
}
