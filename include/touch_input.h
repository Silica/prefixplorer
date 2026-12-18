#pragma once

#include <functional>

#include "SDL3-wrapper/SDL3.h"

#include "ui_types.h"

// タッチ操作を既存のマウス操作へ翻訳する補助レイヤー。
// 位置が意味を持つ操作（タップ / 長押し / ドラッグ）は疑似マウスイベントにし、
// 当たり判定や DnD など既存の UI をそのまま再利用する。
// 1 本指に加えて、2 本指のピンチだけを専用コールバックで通知する。
class TouchInput
{
  public:
	// 指を動かしたときに、その場所で既存 UI に任せる操作。
	enum class DragMode
	{
		None,           // 何もしない（タップと長押しだけ）
		Scroll,         // ホイールでスクロール
		ScrollReversed, // ホイールの符号が逆の画面（ダイアログ）向け
		Mouse,          // 左ドラッグ（画像パン / 分割線 / タブ並べ替え）
	};

	using Emit = std::function<void(const SDL_Event &)>;
	using DragModeAt = std::function<DragMode(const SDL3::Point &)>;
	// 2 本指の距離の変化率と、指の中点（描画座標）。factor は前回からの比率。
	using Pinch = std::function<void(float factor, const SDL3::Point &center)>;

	TouchInput(Emit emit, DragModeAt dragModeAt, Pinch pinch = {});

	// FINGER イベントを処理する。処理したら true。
	// 座標は renderer の描画座標系へ変換してから使う。
	bool HandleEvent(const SDL_Event &event, SDL3::Renderer &renderer);

	// 長押しの時間経過を進める。イベントが来ない間も毎フレーム呼ぶ。
	void Update();

	// 進行中のジェスチャーを取り消す。マウスを押したままなら離す。
	void Cancel();

	// 状態だけを捨てる。アプリ側で既にドラッグを解除したときに使う。
	void Reset();

  private:
	enum class State
	{
		Idle,
		Pending,   // 押した直後。タップか長押しかを待っている
		Scrolling, // ドラッグでスクロール中
		Dragging,  // 左ドラッグ中
		Held,      // 長押しを検出済み
		Pinching,  // 2 本指のピンチ中
		Cancelled, // 動いたが割り当てが無い
	};

	Emit emit_;
	DragModeAt dragModeAt_;
	Pinch pinch_;

	State state_ = State::Idle;
	SDL_FingerID finger_ = 0;
	SDL_FingerID finger2_ = 0;
	SDL_WindowID windowID_ = 0;
	SDL3::Point start_{0, 0};
	SDL3::Point last_{0, 0};
	SDL3::Point last2_{0, 0};
	Uint64 startTicks_ = 0;
	DragMode dragMode_ = DragMode::None;

	// ピンチ中に前回通知した 2 本指の間隔。比率の基準にする。
	float pinchLastDistance_ = 0.0f;

	// 指の移動量をスクロールの行数 / 列数へ積算する。
	int scrollAccumX_ = 0;
	int scrollAccumY_ = 0;
	int scrollSign_ = 1;

	// ダブルタップ判定用。前回のタップから一定時間内なら clicks=2 にする。
	bool hasLastTap_ = false;
	Uint64 lastTapTicks_ = 0;
	SDL3::Point lastTapPoint_{0, 0};

	void HandleMotion(const SDL3::Point &point);
	void BeginPinch(SDL_FingerID fingerID, const SDL3::Point &point);
	void HandlePinchMotion(SDL_FingerID fingerID, const SDL3::Point &point);
	void Finish(const SDL3::Point &point);
	void EmitMotion(const SDL3::Point &point);
	void EmitButton(SDL_EventType type, Uint8 button, const SDL3::Point &point, Uint8 clicks);
	void EmitScroll(const SDL3::Point &point, int deltaX, int deltaY);
	int TapClicks(const SDL3::Point &point, Uint64 now);
};
