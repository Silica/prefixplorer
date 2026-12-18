#pragma once

#include <filesystem>
#include <functional>
#include <optional>
#include <vector>

#include "SDL3-wrapper/SDL3_ttf.h"
#include "dialog.h"
#include "file_operations.h"
#include "ui_types.h"

// コピー/移動ジョブの進行とダイアログ表示をまとめる。
// Dialog の表示自体は行うが、描画・フォント所有・パネル更新は呼び出し側に委ねる。
class TransferController
{
  public:
	using RefreshFn = std::function<void()>;

	bool IsActive() const { return transfer_.has_value(); }

	void Begin(Dialog &dialog, const SDL3::Rect &viewport, SDL3::TTF::Font *font,
			   std::vector<std::filesystem::path> paths, const std::filesystem::path &destination, file_ops::Mode mode);

	// フレームごとに少し進める。完了/キャンセル時はダイアログを閉じ、必要なら結果を表示する。
	void Advance(Dialog &dialog, const SDL3::Rect &viewport, SDL3::TTF::Font *font, const RefreshFn &refresh);

	// ダイアログのキャンセルボタンから呼ぶ。
	void RequestCancel() { transferCanceled_ = true; }

  private:
	void UpdateDialog(Dialog &dialog, const SDL3::Rect &viewport, SDL3::TTF::Font *font);
	void Finish(Dialog &dialog, const SDL3::Rect &viewport, SDL3::TTF::Font *font, const RefreshFn &refresh,
				bool canceled);
	void ShowResult(Dialog &dialog, const SDL3::Rect &viewport, SDL3::TTF::Font *font, const file_ops::Result &result,
					file_ops::Mode mode);

	static constexpr Uint64 frameBudgetMs = 8;

	std::optional<file_ops::TransferJob> transfer_;
	bool transferStarted_ = false;
	bool transferDone_ = false;
	bool transferCanceled_ = false;
};
