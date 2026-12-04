"""Use case: evaluate XPath expressions over a folder of XML files and write one CSV file.

Optionally the same rows also go to an Excel workbook next to the CSV file (same name,
``.xlsx``), with an Info sheet listing the search and an Errors sheet if files failed.
"""

from __future__ import annotations

import csv
import gc
import logging
import os
import time
from collections import deque
from collections.abc import Sequence
from concurrent.futures import Future, ThreadPoolExecutor
from datetime import datetime
from pathlib import Path

from ..domain.errors import OutputFileError, ValidationError, XmlParseError
from ..domain.models import ExportResult, ExportSpec, FileError
from ..domain.rows import FILENAME_COLUMN, column_name, csv_columns
from ..domain.xpath_text import duplicate_headers, is_value_xpath
from ..infrastructure.excel_report import EXCEL_MAX_CELL_CHARS, ExcelReportWriter, ExtraSheet
from ..infrastructure.xml_engine import (
    FileOutcome,
    XPathCache,
    evaluate_file,
    list_xml_files,
    validate_xpath,
)
from .cancellation import CancellationToken, ProgressReporter

log = logging.getLogger(__name__)

MAX_WORKERS = 32
INFLIGHT_BYTES_BUDGET = 256 * 1024 * 1024
"""Upper bound on the summed size of XML files being parsed or waiting to be written.

XPath evaluation needs each file's full lxml tree, which takes roughly 10-20x the file
size in RAM. Many small files still run ``2 x workers`` at a time; a multi-gigabyte
file is admitted alone, so peak memory follows the largest file, not the worker count."""


def default_worker_count() -> int:
    return min(os.cpu_count() or 4, MAX_WORKERS)


def make_spec(
    folder: str,
    xpaths: Sequence[str],
    headers: Sequence[str],
    output: str,
    group_matches: bool,
    max_workers: int | None = None,
    *,
    also_excel: bool = False,
) -> ExportSpec:
    """Validate raw UI input and build an :class:`ExportSpec`. Raises :class:`ValidationError`."""
    folder_path = Path(folder.strip()) if folder.strip() else None
    if folder_path is None or not folder_path.is_dir():
        raise ValidationError(
            "Please select a valid XML folder directory.", title="Invalid XML Folder"
        )
    output_text = output.strip()
    if not output_text:
        raise ValidationError("Please select a CSV output directory.", title="Invalid CSV Output")
    output_path = Path(output_text)
    if output_path.suffix.lower() != ".csv":
        raise ValidationError(
            "Please set a valid output file path ending in .csv.",
            title="CSV Output Path is Invalid",
        )
    if not xpaths:
        raise ValidationError(
            "Please add at least one XPath expression.", title="No XPath Expressions"
        )
    headers = [h.strip() for h in headers]
    if len(headers) != len(xpaths):
        raise ValidationError(
            f"CSV headers length ({len(headers)}) doesn't match XPath expressions "
            f"length ({len(xpaths)})",
            title="Header/XPath Length Mismatch",
        )
    missing = [x for x, h in zip(xpaths, headers, strict=True) if not h]
    if missing:
        raise ValidationError(
            f"Each XPath expression needs a column header.\nMissing a header: {', '.join(missing)}",
            title="Missing CSV Header",
        )
    duplicates = duplicate_headers(headers)
    if duplicates:
        raise ValidationError(
            "Each CSV header must be unique, otherwise columns overwrite each other.\n"
            f"Duplicate: {', '.join(duplicates)}",
            title="Duplicate CSV Headers",
        )
    for xpath in xpaths:
        validate_xpath(xpath)
    return ExportSpec(
        folder=folder_path,
        xpaths=tuple(xpaths),
        headers=tuple(headers),
        output=output_path,
        group_matches=group_matches,
        max_workers=max(1, min(max_workers or default_worker_count(), MAX_WORKERS)),
        also_excel=also_excel,
    )


def _file_size(path: Path) -> int:
    try:
        return path.stat().st_size
    except OSError:
        return 0  # the parser will report the problem


def _process(path: Path, spec: ExportSpec, cache: XPathCache) -> FileOutcome:
    return evaluate_file(path, spec.xpaths, spec.headers, spec.group_matches, cache)


def run_export(
    spec: ExportSpec, reporter: ProgressReporter, token: CancellationToken
) -> ExportResult:
    """Run the export. Rows are written in file-name order.

    Files are processed in parallel with a bounded number of files in flight, and
    results are written by this thread only. Per-file problems are collected in
    ``ExportResult.errors``; a failing output file raises :class:`OutputFileError`.
    On cancellation the CSV (and the Excel copy, if requested) contains the rows
    written so far.
    """
    started = time.perf_counter()
    result = ExportResult(output=spec.output)
    files = list_xml_files(spec.folder)
    result.total_files = len(files)
    if not files:
        raise ValidationError("No XML files found in selected folder.", title="No XML Files Found")

    columns = csv_columns(spec.headers, [is_value_xpath(x) for x in spec.xpaths])
    target = "CSV and Excel" if spec.also_excel else "CSV"
    reporter.message(
        f"Starting search and {target} export of {len(files)} files "
        f"with {spec.max_workers} threads..."
    )
    try:
        spec.output.parent.mkdir(parents=True, exist_ok=True)
        handle = spec.output.open("w", newline="", encoding="utf-8", buffering=1_048_576)
    except PermissionError as exc:
        raise OutputFileError(
            f"Cannot write {spec.output}.\nIs the file open in another program (e.g. Excel)?"
        ) from exc
    except OSError as exc:
        raise OutputFileError(f"Cannot write {spec.output}: {exc}") from exc
    try:
        excel = ExcelReportWriter(spec.excel_output, columns) if spec.excel_output else None
    except BaseException:
        handle.close()
        raise

    sizes = [_file_size(path) for path in files]
    cache = XPathCache()
    window = spec.max_workers * 2
    try:
        with (
            handle,
            ThreadPoolExecutor(spec.max_workers, thread_name_prefix="XMLProcessor") as pool,
        ):
            writer = csv.DictWriter(handle, fieldnames=columns, extrasaction="ignore")
            writer.writeheader()
            pending: deque[tuple[Path, int, Future[FileOutcome]]] = deque()
            inflight_bytes = 0
            next_index = 0
            try:
                while pending or next_index < len(files):
                    while not token.cancelled and next_index < len(files) and len(pending) < window:
                        path, size = files[next_index], sizes[next_index]
                        if pending and inflight_bytes + size > INFLIGHT_BYTES_BUDGET:
                            break  # wait for earlier files to free their trees
                        pending.append((path, size, pool.submit(_process, path, spec, cache)))
                        inflight_bytes += size
                        next_index += 1
                    if token.cancelled:
                        result.cancelled = True
                        break
                    path, size, future = pending.popleft()
                    rows = _collect(path, future, result)
                    if rows:
                        writer.writerows(rows)
                        if excel is not None:
                            excel.write_rows(rows)
                    inflight_bytes -= size
                    del future, rows  # drop the outcome's rows before the next file is admitted
                    reporter.progress(
                        result.processed_files,
                        result.total_files,
                        f"Processed {result.processed_files}/{result.total_files}",
                    )
            except OSError as exc:
                raise OutputFileError(f"Writing {spec.output} failed: {exc}") from exc
            finally:
                for _, _, pending_future in pending:
                    pending_future.cancel()
        pending.clear()
        if excel is not None:
            reporter.message(f"Saving {excel.path.name}...")
            excel.close(_excel_info_sheets(spec, result))
            result.excel_output = excel.path
            result.excel_sheets = excel.sheet_count
            result.excel_truncated_cells = excel.truncated_cells
    except BaseException:
        if excel is not None and result.excel_output is None:
            excel.discard()  # a half-written workbook would not open anyway
        raise
    finally:
        gc.collect()  # release parser buffers and per-thread XPath caches promptly
    result.elapsed_seconds = time.perf_counter() - started
    return result


def _collect(path: Path, future: Future[FileOutcome], result: ExportResult) -> list[dict[str, str]]:
    """Account for one finished file and return its rows."""
    result.processed_files += 1
    try:
        outcome = future.result()
    except XmlParseError as exc:
        log.warning("Skipped unparsable file %s: %s", path, exc.message)
        result.errors.append(FileError(path.name, exc.message))
        return []
    except Exception as exc:  # unexpected per-file failure: log, report, continue
        log.exception("Unexpected error while processing %s", path)
        result.errors.append(FileError(path.name, f"{type(exc).__name__}: {exc}"))
        return []
    for message in outcome.errors:
        log.warning("%s: %s", path.name, message)
        result.errors.append(FileError(path.name, message))
    if outcome.unaligned and outcome.rows:
        result.unaligned_files.append(path.name)
    if outcome.rows:
        result.rows_written += len(outcome.rows)
        result.files_with_matches += 1
    result.total_matches += outcome.total_matches
    return outcome.rows


def _excel_info_sheets(spec: ExportSpec, result: ExportResult) -> list[ExtraSheet]:
    """The search behind the results (so the workbook can be understood on its own)."""
    status = "Cancelled by user" if result.cancelled else "Completed"
    info: list[tuple[str, str]] = [
        ("Created", f"{datetime.now():%Y-%m-%d %H:%M}"),
        ("Status", status),
        ("XML folder", str(spec.folder)),
        ("Files processed", f"{result.processed_files} of {result.total_files}"),
        ("Files with matches", str(result.files_with_matches)),
        ("Total matches", str(result.total_matches)),
        ("Rows", str(result.rows_written)),
        ("Group matches", "Yes, one row per file" if spec.group_matches else "No"),
        ("Errors", str(len(result.errors))),
        ("CSV file", str(spec.output)),
        ("", ""),
        ("Column", "XPath"),
        (FILENAME_COLUMN, "(name of the XML file)"),
    ]
    info.extend(
        (column_name(header, is_value_xpath(xpath)), xpath)
        for header, xpath in zip(spec.headers, spec.xpaths, strict=True)
    )
    sheets = [ExtraSheet("Info", ("Search", "Value"), info)]
    if result.errors:
        sheets.append(
            ExtraSheet(
                "Errors",
                ("File", "Message"),
                ((e.file_name, e.message[:EXCEL_MAX_CELL_CHARS]) for e in result.errors),
            )
        )
    return sheets


def summary_text(result: ExportResult, max_errors: int = 20) -> str:
    """User-facing completion message (same wording as 1.3.x, plus error details)."""
    title = (
        "CSV export aborted by user." if result.cancelled else "CSV export completed successfully!"
    )
    lines = [
        title,
        f"Files processed: {result.processed_files}/{result.total_files}",
        f"Files with matches: {result.files_with_matches}",
        f"Total matches found: {result.total_matches}",
        f"Rows written to CSV: {result.rows_written}",
        f"Output saved: {result.output}",
    ]
    if result.excel_output is not None:
        lines.append(f"Excel copy saved: {result.excel_output}")
        if result.excel_sheets > 1:
            lines.append(
                f"  The rows fill {result.excel_sheets} sheets (Results, Results (2), ...): "
                "one Excel sheet holds at most 1,048,575 rows."
            )
        if result.excel_truncated_cells:
            lines.append(
                f"  {result.excel_truncated_cells} cell(s) were cut to Excel's limit of "
                f"{EXCEL_MAX_CELL_CHARS:,} characters; the CSV file has the full text."
            )
    lines.append(f"Elapsed time: {result.elapsed_seconds:.2f} seconds")
    if result.unaligned_files:
        count = len(result.unaligned_files)
        lines.append(
            f"Warning: in {count} file(s) the XPaths returned different numbers of matches "
            "that could only be paired by position, so the values on one row may not "
            "belong together. Start every XPath with the same element path (for example "
            "//filter[@id='1']/...) or enable 'Group matches into one row per file'."
        )
        lines.extend(f"  {name}" for name in result.unaligned_files[:max_errors])
        if count > max_errors:
            lines.append(f"  ... and {count - max_errors} more")
    if result.errors:
        lines.append(f"Errors encountered: {len(result.errors)}")
        lines.extend(f"  {e.file_name}: {e.message}" for e in result.errors[:max_errors])
        if len(result.errors) > max_errors:
            lines.append(f"  ... and {len(result.errors) - max_errors} more (see log file)")
    return "\n".join(lines)
