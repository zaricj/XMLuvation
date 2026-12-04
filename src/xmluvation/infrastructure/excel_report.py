"""Stream report rows into an Excel workbook (xlsxwriter, constant memory).

Rows are written as they arrive and flushed to temporary files, so memory does not
grow with the row count. Every cell is written as text, like the CSV: values such as
``007`` or long IDs stay unchanged (Excel's "number stored as text" marker is turned
off). A sheet that reaches Excel's row limit continues in ``Results (2)``, ...; extra
sheets such as an info sheet are added when the workbook is closed, after the results.
"""

from __future__ import annotations

import contextlib
from collections.abc import Iterable, Mapping, Sequence
from dataclasses import dataclass
from pathlib import Path
from typing import Any

import xlsxwriter
from xlsxwriter.exceptions import FileCreateError

from ..domain.errors import OutputFileError
from .tabular_export import EXCEL_MAX_ROWS

EXCEL_MAX_CELL_CHARS = 32_767
RESULTS_SHEET = "Results"
_WIDTH_SAMPLE_ROWS = 1_000  # rows measured for column widths
_MIN_WIDTH, _MAX_WIDTH = 8, 60


@dataclass(frozen=True, slots=True)
class ExtraSheet:
    name: str  # at most 31 characters, none of []:*?/\
    header: Sequence[str]
    rows: Iterable[Sequence[str]]


class ExcelReportWriter:
    """Write dict rows (keyed by column name) to ``path``; call :meth:`close` at the end.

    ``path`` is opened for writing immediately, so a file that is locked by Excel is
    reported before the search starts, not after it.
    """

    def __init__(self, path: Path, columns: Sequence[str]) -> None:
        self.path = path
        self.columns = list(columns)
        self.truncated_cells = 0
        self.rows_written = 0
        try:
            path.parent.mkdir(parents=True, exist_ok=True)
            with path.open("wb"):
                pass
        except PermissionError as exc:
            raise OutputFileError(
                f"Cannot write {path}.\nIs the file open in another program (e.g. Excel)?"
            ) from exc
        except OSError as exc:
            raise OutputFileError(f"Cannot write {path}: {exc}") from exc
        self._book = xlsxwriter.Workbook(
            str(path),
            {
                "constant_memory": True,
                "strings_to_numbers": False,
                "strings_to_formulas": False,
                "strings_to_urls": False,
            },
        )
        self._header_format = self._book.add_format({"bold": True, "bottom": 1})
        self._sheets: list[Any] = []
        self._sheet: Any = None
        self._row = 0
        self._widths: list[int] = []
        self._new_results_sheet()

    @property
    def sheet_count(self) -> int:
        return len(self._sheets)

    # -- results ------------------------------------------------------------------------

    def _new_results_sheet(self) -> None:
        if self._sheet is not None:
            self._finish_results_sheet()
        number = len(self._sheets) + 1
        name = RESULTS_SHEET if number == 1 else f"{RESULTS_SHEET} ({number})"
        self._sheet = self._book.add_worksheet(name)
        self._sheets.append(self._sheet)
        self._widths = [len(column) for column in self.columns]
        self._sample_left = _WIDTH_SAMPLE_ROWS
        for col, column in enumerate(self.columns):
            self._sheet.write_string(0, col, column, self._header_format)
        self._sheet.freeze_panes(1, 0)
        self._row = 1

    def write_rows(self, rows: Iterable[Mapping[str, str]]) -> None:
        for row in rows:
            if self._row >= EXCEL_MAX_ROWS:
                self._new_results_sheet()
            measure = self._sample_left > 0
            for col, column in enumerate(self.columns):
                value = row.get(column, "")
                if not value:
                    continue
                if len(value) > EXCEL_MAX_CELL_CHARS:
                    value = value[:EXCEL_MAX_CELL_CHARS]
                    self.truncated_cells += 1
                self._sheet.write_string(self._row, col, value)
                if measure and len(value) > self._widths[col]:
                    self._widths[col] = len(value)
            self._sample_left -= 1
            self._row += 1
            self.rows_written += 1

    def _finish_results_sheet(self) -> None:
        last_col = len(self.columns) - 1
        self._sheet.autofilter(0, 0, max(self._row - 1, 0), last_col)
        self._sheet.ignore_errors({"number_stored_as_text": f"A1:XFD{EXCEL_MAX_ROWS}"})
        for col, width in enumerate(self._widths):
            self._sheet.set_column(col, col, min(max(width + 2, _MIN_WIDTH), _MAX_WIDTH))

    # -- closing ------------------------------------------------------------------------

    def close(self, extra_sheets: Sequence[ExtraSheet] = ()) -> None:
        """Finish the result sheets, add ``extra_sheets`` and write the file."""
        self._finish_results_sheet()
        for extra in extra_sheets:
            self._write_extra(extra)
        try:
            self._book.close()
        except FileCreateError as exc:
            raise OutputFileError(
                f"Cannot write {self.path}.\nIs the file open in another program (e.g. Excel)?"
            ) from exc
        except OSError as exc:
            raise OutputFileError(f"Writing {self.path} failed: {exc}") from exc

    def discard(self) -> None:
        """Abandon the workbook after a failure: release its temporary files, delete it."""
        with contextlib.suppress(Exception):
            self._book.close()
        with contextlib.suppress(OSError):
            self.path.unlink(missing_ok=True)

    def _write_extra(self, extra: ExtraSheet) -> None:
        sheet = self._book.add_worksheet(extra.name)
        widths = [len(h) for h in extra.header]
        for col, title in enumerate(extra.header):
            sheet.write_string(0, col, title, self._header_format)
        for row_number, row in enumerate(extra.rows, start=1):
            for col, value in enumerate(row):
                if value:
                    text = str(value)[:EXCEL_MAX_CELL_CHARS]
                    sheet.write_string(row_number, col, text)
                    if col < len(widths):
                        widths[col] = max(widths[col], len(text))
        sheet.freeze_panes(1, 0)
        for col, width in enumerate(widths):
            sheet.set_column(col, col, min(max(width + 2, _MIN_WIDTH), 100))
