"""Utilities page: Lobster XML export clean-up."""

from __future__ import annotations

from PySide6.QtCore import Signal

from ...application.profile_cleanup import (
    CleanupPlan,
    CleanupResult,
    apply_cleanup,
    describe_plan,
    plan_cleanup,
)
from ..tasks import TaskRunner
from .base import ViewModel


class ProfileCleanupViewModel(ViewModel):
    """``log_appended`` targets the Utilities tab's output pane."""

    cleanup_confirmation_requested = Signal(object)  # CleanupPlan
    cleanup_running_changed = Signal(bool)

    def __init__(self, runner: TaskRunner) -> None:
        super().__init__()
        self._runner = runner

    def plan_cleanup(self, csv_path: str, folder: str) -> None:
        self.cleanup_running_changed.emit(True)
        self._runner.start(
            lambda _ctx: plan_cleanup(csv_path, folder),
            on_success=self._planned,
            on_error=self._cleanup_failed,
        )

    def _planned(self, plan: CleanupPlan) -> None:
        for line in describe_plan(plan):
            self.log_appended.emit(line)
        if not plan.delete:
            self.log_appended.emit("Cleanup completed. Nothing to delete.")
            self.cleanup_running_changed.emit(False)
            return
        self.cleanup_confirmation_requested.emit(plan)

    def _cleanup_failed(self, error: BaseException) -> None:
        self.cleanup_running_changed.emit(False)
        self.report_error(error, "Cleanup Error")

    def confirm_cleanup(self, plan: CleanupPlan, confirmed: bool) -> None:
        if not confirmed:
            self.log_appended.emit("Cleanup cancelled. No files were deleted.")
            self.cleanup_running_changed.emit(False)
            return
        self._runner.start(
            lambda ctx: apply_cleanup(plan, ctx, ctx.token),
            on_success=self._cleaned,
            on_error=self._cleanup_failed,
            on_message=self.log_appended.emit,
            on_finished=lambda: self.cleanup_running_changed.emit(False),
        )

    def _cleaned(self, result: CleanupResult) -> None:
        summary = f"Cleanup completed. Deleted {len(result.deleted)} files."
        if result.failed:
            summary += f" {len(result.failed)} file(s) could not be deleted."
        self.log_appended.emit(summary)
