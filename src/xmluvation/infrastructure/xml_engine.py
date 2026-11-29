"""lxml adapter: parsing, XPath compilation/evaluation and document inspection.

Parser policy
-------------
* Network access and DTD loading are disabled; only internal entities are expanded
  (lxml's default since 5.0, set explicitly here).
* The export parser uses ``recover=True`` and ``huge_tree=True`` (legacy behaviour):
  profile exports can be very large, and partially broken files still yield results.
* The inspection parser is strict so the user sees syntax errors when reading a file.
"""

from __future__ import annotations

import logging
import re
import threading
from collections.abc import Callable, Iterable, Sequence
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

from lxml import etree

from ..domain.errors import InvalidXPathError, XmlParseError
from ..domain.models import ColumnValues, XmlIndex
from ..domain.rows import build_rows
from ..domain.xpath_text import find_row_anchor, is_value_xpath

log = logging.getLogger(__name__)

_ENCODING_DECL = re.compile(rb"""encoding\s*=\s*["']([A-Za-z0-9._-]+)["']""")


def export_parser() -> etree.XMLParser:
    return etree.XMLParser(
        recover=True, huge_tree=True, resolve_entities="internal", no_network=True, load_dtd=False
    )


def inspect_parser() -> etree.XMLParser:
    return etree.XMLParser(resolve_entities="internal", no_network=True, load_dtd=False)


def compile_xpath(expression: str) -> etree.XPath:
    """Compile an XPath 1.0 expression. Raises :class:`InvalidXPathError`."""
    try:
        return etree.XPath(expression, smart_strings=False)
    except etree.XPathSyntaxError as exc:
        raise InvalidXPathError(expression, str(exc)) from exc


def validate_xpath(expression: str) -> None:
    compile_xpath(expression)


class XPathCache:
    """Compiled XPaths, cached per thread (compile once per worker, not once per file)."""

    def __init__(self) -> None:
        self._local = threading.local()

    def get(self, expression: str) -> etree.XPath:
        cache: dict[str, etree.XPath] | None = getattr(self._local, "cache", None)
        if cache is None:
            cache = self._local.cache = {}
        compiled = cache.get(expression)
        if compiled is None:
            compiled = cache[expression] = compile_xpath(expression)
        return compiled


def format_match_value(match: Any) -> str:
    """Normalise an XPath result item to single-line text."""
    if isinstance(match, str):
        value = match.strip()
    elif isinstance(match, (bool, int, float)):
        value = str(match)
    elif getattr(match, "text", None):
        value = match.text.strip()
    elif hasattr(match, "tag"):
        value = f"<{match.tag}>"
    else:
        value = "" if match is None else str(match)
    if "\n" in value or "\r" in value:
        value = value.replace("\r\n", " ").replace("\n", " ").replace("\r", " ")
    return value


def list_xml_files(folder: Path) -> list[Path]:
    """``*.xml`` files directly in ``folder`` (case-insensitive), sorted by name."""
    files = [p for p in folder.iterdir() if p.suffix.lower() == ".xml" and p.is_file()]
    return sorted(files, key=lambda p: (p.name.casefold(), p.name))


def count_xml_files(folder: Path) -> int:
    return sum(1 for p in folder.iterdir() if p.suffix.lower() == ".xml" and p.is_file())


@dataclass(slots=True)
class FileOutcome:
    rows: list[dict[str, str]] = field(default_factory=list)
    total_matches: int = 0
    errors: list[str] = field(default_factory=list)
    unaligned: bool = False  # ungrouped rows were paired by position with unequal match counts


def parse_for_export(path: Path) -> etree._Element:
    try:
        tree = etree.parse(str(path), export_parser())
    except (etree.XMLSyntaxError, OSError) as exc:
        raise XmlParseError(f"{path.name}: {exc}") from exc
    root = tree.getroot()
    if root is None:
        raise XmlParseError(f"{path.name}: document is empty")
    return root


def _evaluate(compiled: etree.XPath, context: Any, expression: str, errors: list[str]) -> Any:
    try:
        return compiled(context)
    except etree.XPathEvalError as exc:
        errors.append(f"XPath '{expression}' failed: {exc}")
        return []


def evaluate_file(
    path: Path,
    xpaths: Sequence[str],
    headers: Sequence[str],
    group_matches: bool,
    cache: XPathCache,
) -> FileOutcome:
    """Evaluate all XPaths against one file and build its CSV rows.

    XPaths are evaluated with the document's root element as context node. Arbitrary
    XPath 1.0 (ancestors, siblings, ``count()``, predicates over later nodes) needs the
    whole tree, so the file is parsed completely; memory is bounded by the export's
    in-flight byte budget instead. The tree is released before rows are assembled.
    Raises :class:`XmlParseError` if the file cannot be parsed at all.
    """
    outcome = FileOutcome()
    root = parse_for_export(path)
    columns = _evaluate_columns(root, xpaths, headers, group_matches, cache, outcome)
    del root  # values are plain str (smart_strings=False): the tree can be freed now
    outcome.rows, outcome.total_matches = build_rows(path.stem, columns, group_matches)
    return outcome


def _evaluate_columns(
    root: etree._Element,
    xpaths: Sequence[str],
    headers: Sequence[str],
    group_matches: bool,
    cache: XPathCache,
    outcome: FileOutcome,
) -> list[ColumnValues]:
    row_elements: list[Any] = []
    relative: dict[str, str] = {}
    if not group_matches:
        anchor = find_row_anchor([x for x in xpaths if is_value_xpath(x)])
        if anchor is not None and _compiles(anchor.anchor, cache):
            found = _evaluate(cache.get(anchor.anchor), root, anchor.anchor, outcome.errors)
            row_elements = list(found) if isinstance(found, list) else []
            relative = anchor.relative

    anchored = _anchored_values(row_elements, xpaths, relative, cache, outcome)
    columns: list[ColumnValues] = []
    for xpath, header in zip(xpaths, headers, strict=True):
        if is_value_xpath(xpath):
            if xpath in anchored:
                values, match_total = anchored[xpath]
            else:
                matches = _evaluate(cache.get(xpath), root, xpath, outcome.errors)
                values = [format_match_value(m) for m in _as_list(matches)]
                match_total = len(values)
            columns.append(ColumnValues(header, True, tuple(values), match_total))
        else:
            matches = _evaluate(cache.get(xpath), root, xpath, outcome.errors)
            columns.append(ColumnValues(header, False, (), _match_count(matches, xpath, outcome)))
    if not group_matches and not anchored:
        lengths = {len(c.values) for c in columns if c.is_value_column and c.values}
        # Matches are paired by position; with different counts that pairing is a guess.
        outcome.unaligned = len(lengths) > 1
    return columns


def _anchored_values(
    row_elements: Sequence[Any],
    xpaths: Sequence[str],
    relative: dict[str, str],
    cache: XPathCache,
    outcome: FileOutcome,
) -> dict[str, tuple[list[str], int]]:
    """Column values for an anchored export: one block of rows per anchor element.

    A block has as many rows as the column with the most matches under that element, so
    no match is dropped and none moves to another element's rows. A column with a single
    match repeats it on every row of the block; other columns pad the block with ``""``.
    Returns ``{xpath: (values, match_total)}`` for the anchored XPaths.
    """
    if not row_elements:
        return {}
    anchored = [x for x in dict.fromkeys(xpaths) if x in relative]
    values: dict[str, list[str]] = {x: [] for x in anchored}
    totals = dict.fromkeys(anchored, 0)
    for element in row_elements:
        found: dict[str, list[str]] = {}
        for x in anchored:
            matches = _evaluate(cache.get(relative[x]), element, relative[x], outcome.errors)
            found[x] = [format_match_value(m) for m in _as_list(matches)]
        size = max([1, *(len(v) for v in found.values())])
        if len({len(v) for v in found.values() if len(v) > 1}) > 1:
            outcome.unaligned = True  # several multi-match columns, paired by position
        for x, matches in found.items():
            totals[x] += sum(1 for v in matches if v)
            block = matches * size if len(matches) == 1 else matches + [""] * (size - len(matches))
            values[x].extend(block)
    return {x: (values[x], totals[x]) for x in anchored}


def _compiles(expression: str, cache: XPathCache) -> bool:
    """False if a derived expression (a row anchor) is not valid XPath: export without it."""
    try:
        cache.get(expression)
    except InvalidXPathError:
        log.warning("Row anchor %r is not a valid XPath; exporting without it", expression)
        return False
    return True


def _as_list(result: Any) -> list[Any]:
    return result if isinstance(result, list) else [result]


def _match_count(result: Any, xpath: str, outcome: FileOutcome) -> int:
    if isinstance(result, list):
        return len(result)
    if isinstance(result, bool):
        return int(result)
    if isinstance(result, float) and result.is_integer() and result >= 0:
        return int(result)  # e.g. count(...)
    outcome.errors.append(
        f"XPath '{xpath}' returned a single value ({result!r}); "
        "end it with /text() or /@attribute to export values"
    )
    return 0


# --------------------------------------------------------------------------- inspection


def detect_declared_encoding(path: Path) -> str:
    with path.open("rb") as handle:
        head = handle.read(512)
    match = _ENCODING_DECL.search(head.split(b"?>", 1)[0]) if head.startswith(b"<?xml") else None
    return match.group(1).decode("ascii") if match else "utf-8"


MAX_DISTINCT_VALUES = 1000
"""Distinct values kept per tag and per (tag, attribute) for the builder's comboboxes.

Without a cap, a multi-gigabyte file with unique IDs would keep every value in memory
(and the combobox would freeze filling millions of items)."""

_CANCEL_CHECK_EVERY = 10_000  # streaming events between cancellation checks


def _add_capped(index: dict[Any, set[str]], key: Any, value: str) -> bool:
    """Add ``value`` to ``index[key]``; return False if the set is full and it was new."""
    values = index.get(key)
    if values is None:
        values = index[key] = set()
    if len(values) < MAX_DISTINCT_VALUES or value in values:
        values.add(value)
        return True
    return False


class _IndexBuilder:
    def __init__(self) -> None:
        self.tags: set[str] = set()
        self.namespaces: set[str] = set()
        self.tag_to_values: dict[str, set[str]] = {}
        self.tag_to_attributes: dict[str, set[str]] = {}
        self.tag_attr_to_values: dict[tuple[str, str], set[str]] = {}
        self.element_count = 0  # includes comments and processing instructions
        self.values_capped = False

    def add(self, element: Any) -> None:
        self.element_count += 1
        tag = element.tag
        if not isinstance(tag, str):  # comment / processing instruction / entity
            return
        self.tags.add(tag)
        if tag.startswith("{"):
            self.namespaces.add(tag[1:].split("}", 1)[0])
        text = element.text
        if text and text.strip() and not _add_capped(self.tag_to_values, tag, text.strip()):
            self.values_capped = True
        for attr, value in element.attrib.items():
            self.tag_to_attributes.setdefault(tag, set()).add(attr)
            if not _add_capped(self.tag_attr_to_values, (tag, attr), value):
                self.values_capped = True

    def build(
        self, path: Path, root_tag: str, encoding: str, size: int, preview: str, truncated: bool
    ) -> XmlIndex:
        return XmlIndex(
            file_path=path,
            root_tag=root_tag,
            element_count=self.element_count,
            encoding=encoding,
            size_bytes=size,
            tags=tuple(sorted(self.tags)),
            namespaces=tuple(sorted(self.namespaces)),
            tag_to_values={k: tuple(sorted(v)) for k, v in self.tag_to_values.items()},
            tag_to_attributes={k: tuple(sorted(v)) for k, v in self.tag_to_attributes.items()},
            tag_attr_to_values={k: tuple(sorted(v)) for k, v in self.tag_attr_to_values.items()},
            preview_text=preview,
            preview_truncated=truncated,
            values_capped=self.values_capped,
        )


def inspect_file(
    path: Path, preview_limit_bytes: int, check_cancelled: Callable[[], None] | None = None
) -> XmlIndex:
    """Index tags/attributes/values and produce a text preview.

    Files up to ``preview_limit_bytes`` are fully parsed and pretty-printed. Larger
    files are indexed in streaming mode (``iterparse``, elements cleared as soon as
    they end) and the preview shows the beginning of the raw text only.
    ``check_cancelled`` is called periodically while streaming and may raise.
    Raises :class:`XmlParseError`.
    """
    size = path.stat().st_size
    encoding = detect_declared_encoding(path)
    builder = _IndexBuilder()
    try:
        if size <= preview_limit_bytes:
            root = etree.parse(str(path), inspect_parser()).getroot()
            for element in root.iter():
                builder.add(element)
            preview = etree.tostring(root, encoding="unicode", pretty_print=True)
            return builder.build(path, root.tag, encoding, size, preview, False)
        root_tag = _stream_index(path, builder, check_cancelled)
    except (etree.XMLSyntaxError, OSError) as exc:
        raise XmlParseError(str(exc)) from exc
    return builder.build(
        path, root_tag, encoding, size, _raw_preview(path, preview_limit_bytes, encoding), True
    )


def _stream_index(
    path: Path, builder: _IndexBuilder, check_cancelled: Callable[[], None] | None
) -> str:
    root_tag = ""
    events: Iterable[tuple[str, Any]] = etree.iterparse(
        str(path),
        events=("start", "end", "comment", "pi"),
        resolve_entities="internal",
        no_network=True,
        load_dtd=False,
        huge_tree=True,  # only one element's subtree is in memory at a time
    )
    for count, (event, element) in enumerate(events, start=1):
        if check_cancelled is not None and count % _CANCEL_CHECK_EVERY == 0:
            check_cancelled()
        if event == "start":
            if not root_tag:
                root_tag = element.tag
            continue
        builder.add(element)
        if event == "end":
            # Free the finished element and every already-processed sibling, so the
            # partial tree never grows beyond the current path from the root.
            element.clear(keep_tail=True)
            parent = element.getparent()
            if parent is not None:
                while element.getprevious() is not None:
                    del parent[0]
    del events
    return root_tag


def _raw_preview(path: Path, limit_bytes: int, encoding: str) -> str:
    with path.open("rb") as handle:
        head = handle.read(limit_bytes)
    try:
        text = head.decode(encoding, errors="replace")
    except LookupError:
        text = head.decode("utf-8", errors="replace")
    cut = text.rfind("\n")
    return text[:cut] if cut > 0 else text
