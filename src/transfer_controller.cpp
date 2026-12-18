#include "transfer_controller.h"

#include <string>
#include <utility>

void TransferController::Begin(Dialog &dialog, const SDL3::Rect &viewport, SDL3::TTF::Font *font,
							   std::vector<std::filesystem::path> paths, const std::filesystem::path &destination,
							   file_ops::Mode mode)
{
	transfer_.emplace(std::move(paths), destination, mode);
	transferStarted_ = false;
	transferDone_ = false;
	transferCanceled_ = false;
	const bool move = mode == file_ops::Mode::Move;
	dialog.Open(move ? "移動" : "コピー", move ? "ファイルを移動しています。" : "ファイルをコピーしています。",
				{Dialog::Button::Make(
					"キャンセル", [this] { RequestCancel(); }, Dialog::ButtonKind::Cancel)},
				viewport, font, Dialog::Progress{true, false, 0.0f, "準備中..."});
	UpdateDialog(dialog, viewport, font);
}

void TransferController::UpdateDialog(Dialog &dialog, const SDL3::Rect &viewport, SDL3::TTF::Font *font)
{
	if (!transfer_ || !dialog.IsOpen()) return;
	const auto &progress = transfer_->progress();
	const bool move = transfer_->mode() == file_ops::Mode::Move;
	const float ratio =
		progress.total == 0 ? 0.0f : static_cast<float>(progress.completed) / static_cast<float>(progress.total);
	dialog.SetMessage((move ? "移動 " : "コピー ") + std::to_string(progress.completed) + " / " +
						  std::to_string(progress.total) + " 件",
					  viewport, font);
	std::string label = move ? "移動中: " : "コピー中: ";
	label += progress.current.empty() ? "完了" : progress.current;
	dialog.SetProgress(ratio, std::move(label));
}

void TransferController::Advance(Dialog &dialog, const SDL3::Rect &viewport, SDL3::TTF::Font *font,
								 const RefreshFn &refresh)
{
	if (!transfer_) return;
	if (transferCanceled_)
	{
		Finish(dialog, viewport, font, refresh, true);
		return;
	}
	if (!transferStarted_)
	{
		transferStarted_ = true;
		UpdateDialog(dialog, viewport, font);
		return;
	}
	if (transferDone_)
	{
		Finish(dialog, viewport, font, refresh, false);
		return;
	}

	const Uint64 start = SDL_GetTicks();
	do { transferDone_ = !transfer_->Step(); } while (!transferDone_ && SDL_GetTicks() - start < frameBudgetMs);
	UpdateDialog(dialog, viewport, font);
}

void TransferController::ShowResult(Dialog &dialog, const SDL3::Rect &viewport, SDL3::TTF::Font *font,
									const file_ops::Result &result, file_ops::Mode)
{
	std::string message;
	if (!result.skipped.empty())
	{
		message += "次の項目は既に同じフォルダーにあるため移動しませんでした。\n";
		for (const auto &name : result.skipped) message += "  " + name + "\n";
	}
	if (!result.errors.empty())
	{
		if (!message.empty()) message += "\n";
		message += "次の項目を処理できませんでした。\n";
		for (const auto &error : result.errors) message += "  " + error + "\n";
	}
	if (message.empty()) return;
	if (message.back() == '\n') message.pop_back();
	dialog.Open("ファイル操作", std::move(message), {Dialog::Button::Make("閉じる", {}, Dialog::ButtonKind::Cancel)},
				viewport, font);
}

void TransferController::Finish(Dialog &dialog, const SDL3::Rect &viewport, SDL3::TTF::Font *font,
								const RefreshFn &refresh, bool canceled)
{
	if (!transfer_) return;
	const auto result = transfer_->result();
	const bool move = transfer_->mode() == file_ops::Mode::Move;
	transfer_.reset();
	transferStarted_ = false;
	transferDone_ = false;
	transferCanceled_ = false;
	dialog.Close();
	if (refresh) refresh();

	if (canceled)
	{
		dialog.Open("ファイル操作", std::string(move ? "移動" : "コピー") + "をキャンセルしました。",
					{Dialog::Button::Make("閉じる", {}, Dialog::ButtonKind::Cancel)}, viewport, font);
		return;
	}
	ShowResult(dialog, viewport, font, result, move ? file_ops::Mode::Move : file_ops::Mode::Copy);
}
