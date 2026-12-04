"""The list of XPath expressions, their CSV headers and the recent-expressions history."""

from __future__ import annotations

from PySide6.QtCore import Signal

from ...application.xml_inspection import validate_xpath
from ...domain.errors import InvalidXPathError
from ...domain.models import BuildCriteria, XPathPreset
from ...domain.xpath_build import build_xpath
from ...domain.xpath_text import generate_header, smart_split
from ...infrastructure.settings_store import MAX_RECENT_EXPRESSIONS, SettingsStore
from .base import ViewModel


class XPathWorkspaceViewModel(ViewModel):
    # list[tuple[str, str]]: one (expression, header) pair per CSV column, in order
    columns_changed = Signal(list)
    expression_input_changed = Signal(str)
    recent_changed = Signal(list)

    def __init__(self, settings: SettingsStore) -> None:
        super().__init__()
        self._settings = settings
        self._expressions: list[str] = []
        self._headers: list[str] = []  # one per expression, same order
        self._recent = settings.recent_xpath_expressions

    # -- state ------------------------------------------------------------------------

    @property
    def expressions(self) -> list[str]:
        return list(self._expressions)

    @property
    def headers(self) -> list[str]:
        return list(self._headers)

    @property
    def columns(self) -> list[tuple[str, str]]:
        return list(zip(self._expressions, self._headers, strict=True))

    @property
    def recent(self) -> list[str]:
        return list(self._recent)

    def _set_columns(self, expressions: list[str], headers: list[str]) -> None:
        self._expressions = expressions
        self._headers = headers
        self.columns_changed.emit(self.columns)

    # -- commands -----------------------------------------------------------------------

    def build_expression(self, criteria: BuildCriteria) -> str:
        xpath = build_xpath(criteria)
        if xpath:
            self.log_appended.emit(f"Built XPath: {xpath}")
        else:
            self.log_appended.emit("No XPath expression built, select at least a tag name.")
        self.expression_input_changed.emit(xpath)
        return xpath

    def _check_expressions(self, candidates: list[str], others: list[str]) -> bool:
        """Warn and return False unless every candidate is new and valid XPath."""
        duplicates = [c for c in candidates if c in others]
        duplicates += [c for i, c in enumerate(candidates) if c in candidates[:i]]
        if duplicates:
            self.info(
                "Duplicate XPath Expression",
                "Cannot add duplicate XPath expression:\n" + "\n".join(dict.fromkeys(duplicates)),
            )
            return False
        for candidate in candidates:
            try:
                validate_xpath(candidate)
            except InvalidXPathError as exc:
                self.log_appended.emit("XPath syntax is invalid")
                self.warning(exc.title, exc.message)
                return False
        return True

    def add_expressions(self, text: str, criteria: BuildCriteria | None = None) -> bool:
        """Validate and add one or more comma-separated expressions; all or nothing."""
        candidates = smart_split(text)
        if not candidates:
            self.info("Empty XPath", "Please enter a XPath expression.")
            return False
        if not self._check_expressions(candidates, self._expressions):
            return False

        use_criteria = criteria if len(candidates) == 1 else None
        new_headers: list[str] = []
        for candidate in candidates:
            new_headers.append(
                generate_header(candidate, use_criteria, self._headers + new_headers)
            )
            self._add_recent(candidate)
        self._set_columns(self._expressions + candidates, self._headers + new_headers)
        self.expression_input_changed.emit("")
        return True

    def set_expression(self, row: int, text: str) -> bool:
        """Replace the expression in ``row``; an invalid or duplicate one is rejected.

        The row keeps its header. ``columns_changed`` is emitted either way, so a view
        that edited the cell in place shows the stored value again after a rejection.
        """
        if not 0 <= row < len(self._expressions):
            return False
        expression = text.strip()
        old = self._expressions[row]
        if expression == old:
            self.columns_changed.emit(self.columns)  # undo cosmetic whitespace edits
            return True
        others = self._expressions[:row] + self._expressions[row + 1 :]
        if not expression:
            self.info("Empty XPath", "An XPath expression cannot be empty.")
            accepted = False
        else:
            accepted = self._check_expressions([expression], others)
        if accepted:
            expressions = list(self._expressions)
            expressions[row] = expression
            self._set_columns(expressions, list(self._headers))
            self._add_recent(expression)
            self.log_appended.emit(f"Changed expression in row {row + 1}: {old} -> {expression}")
        else:
            self.columns_changed.emit(self.columns)
        return accepted

    def set_header(self, row: int, text: str) -> bool:
        """Rename the CSV header of ``row``; an empty header keeps the old one."""
        if not 0 <= row < len(self._headers):
            return False
        header = text.strip()
        if not header:
            self.log_appended.emit("A CSV header cannot be empty, the previous one was kept.")
            self.columns_changed.emit(self.columns)
            return False
        headers = list(self._headers)
        headers[row] = header
        self._set_columns(list(self._expressions), headers)
        return True

    def remove_at(self, row: int) -> None:
        if not 0 <= row < len(self._expressions):
            self.log_appended.emit("No item selected to delete.")
            return
        removed = self._expressions[row]
        self._set_columns(
            self._expressions[:row] + self._expressions[row + 1 :],
            self._headers[:row] + self._headers[row + 1 :],
        )
        self.log_appended.emit(f"Removed item: {removed} at row {row}")

    def remove_all(self) -> None:
        if not self._expressions:
            self.log_replaced.emit("No items to delete in list.")
            return
        self._set_columns([], [])
        self.log_replaced.emit("Deleted all items from the list.")

    def apply_preset(self, preset: XPathPreset) -> None:
        """Load a preset; headers pair with expressions by position.

        A preset saved with fewer headers than expressions gets generated headers for the
        rest, and surplus headers are dropped.
        """
        expressions = list(preset.xpaths)
        headers = [h.strip() for h in preset.headers[: len(expressions)]]
        for i, expression in enumerate(expressions):
            if i >= len(headers):
                headers.append(generate_header(expression, None, headers))
            elif not headers[i]:
                headers[i] = generate_header(expression, None, headers)
        if len(preset.headers) != len(expressions):
            self.log_appended.emit(
                f"The preset '{preset.name}' has {len(preset.headers)} headers for "
                f"{len(expressions)} expressions; check the column headers before exporting."
            )
        self._set_columns(expressions, headers)

    def use_recent(self, expression: str) -> None:
        self.expression_input_changed.emit(expression)

    def clear_recent(self) -> None:
        self._recent = []
        self._settings.recent_xpath_expressions = []
        self.recent_changed.emit([])
        self.log_replaced.emit("Cleared recent XPath expressions.")

    def _add_recent(self, expression: str) -> None:
        if expression in self._recent:
            return
        self._recent = [expression, *self._recent][:MAX_RECENT_EXPRESSIONS]
        self._settings.recent_xpath_expressions = self._recent
        self.recent_changed.emit(list(self._recent))
