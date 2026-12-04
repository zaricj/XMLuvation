"""CSV tools page: conversion."""

from __future__ import annotations

from PySide6.QtCore import Signal

from ...application.csv_tools import ConversionResult, convert_csv, suggested_output_type
from ..tasks import TaskRunner
from .base import ViewModel


class CsvToolsViewModel(ViewModel):
    """``log_appended`` targets the CSV tab's output pane."""

    conversion_running_changed = Signal(bool)
    converted_file_changed = Signal(str)

    def __init__(self, runner: TaskRunner) -> None:
        super().__init__()
        self._runner = runner

    # -- conversion ---------------------------------------------------------------------

    def convert(
        self,
        csv_path: str,
        output_type: str,
        write_index: bool,
        delimiter: str | None = None,
    ) -> None:
        """``delimiter`` (as typed by the user) overrides detection; ``None`` detects it."""
        self.conversion_running_changed.emit(True)
        self._runner.start(
            lambda ctx: convert_csv(csv_path, output_type, write_index, ctx, delimiter),
            on_success=self._converted,
            on_error=lambda e: self.report_error(e, "Conversion Error"),
            on_message=self.log_appended.emit,
            on_finished=lambda: self.conversion_running_changed.emit(False),
        )

    @staticmethod
    def suggested_output_type(path: str, current: str) -> str | None:
        """Output type to select for a newly chosen input file (``None``: keep ``current``)."""
        return suggested_output_type(path, current)

    def _converted(self, result: ConversionResult) -> None:
        self.log_appended.emit(
            f"Successfully converted:\n{result.source.name} -> {result.output.name}"
        )
        self.converted_file_changed.emit(str(result.output))
