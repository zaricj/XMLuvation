"""Characterisation tests: the new export pipeline must reproduce the legacy CSV output.

Golden files in ``tests/golden`` were produced by the 1.3.5 engine (rows normalised to
file-name order, which is now the guaranteed order).
"""

from __future__ import annotations

import os
import stat
from pathlib import Path

import pytest

from tests.conftest import GOLDEN
from xmluvation.application.cancellation import CancellationToken, NullReporter
from xmluvation.application.export_xpath_csv import make_spec, run_export, summary_text
from xmluvation.domain.errors import InvalidXPathError, OutputFileError, ValidationError


def _spec(folder: Path, out: Path, xpaths: list[str], headers: list[str], group: bool):
    return make_spec(str(folder), xpaths, headers, str(out), group, 4)


@pytest.mark.parametrize("group", [False, True])
@pytest.mark.parametrize(
    "case_name",
    ["all_filters", "anchored_units", "profile_overview", "element_counts", "conf_usage"],
)
def test_export_matches_legacy_golden(
    tmp_path: Path, profiles_dir: Path, golden_cases: dict, case_name: str, group: bool
) -> None:
    case = golden_cases["export"][case_name]
    out = tmp_path / "out.csv"
    result = run_export(
        _spec(profiles_dir, out, case["xpaths"], case["headers"], group),
        NullReporter(),
        CancellationToken(),
    )
    golden = GOLDEN / f"{case_name}__group_{str(group).lower()}.csv"
    assert out.read_text(encoding="utf-8") == golden.read_text(encoding="utf-8")
    assert result.total_files == 4
    assert result.processed_files == 4
    assert not result.cancelled


def test_row_order_is_deterministic(tmp_path: Path, profiles_dir: Path, golden_cases: dict) -> None:
    case = golden_cases["export"]["all_filters"]
    outputs = []
    for i in range(3):
        out = tmp_path / f"o{i}.csv"
        run_export(
            _spec(profiles_dir, out, case["xpaths"], case["headers"], False),
            NullReporter(),
            CancellationToken(),
        )
        outputs.append(out.read_bytes())
    assert outputs[0] == outputs[1] == outputs[2]


def test_unparsable_file_is_reported_not_silent(tmp_path: Path) -> None:
    (tmp_path / "good.xml").write_text("<r><a id='1'/></r>", encoding="utf-8")
    (tmp_path / "empty.xml").write_text("", encoding="utf-8")
    out = tmp_path / "out.csv"
    result = run_export(
        _spec(tmp_path, out, ["//a/@id"], ["ID"], False), NullReporter(), CancellationToken()
    )
    assert [e.file_name for e in result.errors] == ["empty.xml"]
    assert result.rows_written == 1
    assert "Errors encountered: 1" in summary_text(result)


def test_count_function_is_supported(tmp_path: Path) -> None:
    (tmp_path / "a.xml").write_text("<r><a/><a/><a/></r>", encoding="utf-8")
    out = tmp_path / "out.csv"
    result = run_export(
        _spec(tmp_path, out, ["count(//a)"], ["As"], False), NullReporter(), CancellationToken()
    )
    assert out.read_text(encoding="utf-8").splitlines() == ["Filename,As Match Count", "a,3"]
    assert not result.errors


@pytest.mark.parametrize("group", [False, True])
def test_descendant_steps_after_a_common_path_are_exported(tmp_path: Path, group: bool) -> None:
    # "/root//x" and "/root//y" share "/root/", which must not become a (broken) row anchor.
    (tmp_path / "a.xml").write_text(
        "<root><g><x>1</x><y>a</y></g><g><x>2</x><y>b</y></g></root>", encoding="utf-8"
    )
    out = tmp_path / "out.csv"
    result = run_export(
        _spec(tmp_path, out, ["/root//x/text()", "/root//y/text()"], ["X", "Y"], group),
        NullReporter(),
        CancellationToken(),
    )
    assert not result.errors
    expected = ["a,1; 2,a; b"] if group else ["a,1,a", "a,2,b"]
    assert out.read_text(encoding="utf-8").splitlines() == ["Filename,X,Y", *expected]


_PROFILE = """<datawizardprofile><active>true</active>
  <node name="N1"><field name="F1">
    <filter id="128" description="auto(a,b)"><a type="constant" fieldconstant="A1"/></filter>
    <filter id="9" description="other"><a fieldconstant="X"/></filter>
  </field>
  <field name="F2">
    <filter id="145" description="auto(a,b,c,d)"><a type="constant" fieldconstant="A2"/>
      <b fieldconstant="1"/><c fieldconstant="99"/></filter>
    <filter id="145" description="auto(a,b,c,d)"><a type="variable" fieldconstant="A3"/>
      <b fieldconstant="2"/></filter>
  </field></node>
  <node name="N2"><response><active>false</active></response></node>
</datawizardprofile>"""


def _export(folder: Path, out: Path, xpaths: list[str], group: bool = False):
    headers = [f"H{i}" for i in range(len(xpaths))]
    spec = _spec(folder, out, xpaths, headers, group)
    result = run_export(spec, NullReporter(), CancellationToken())
    return result, out.read_text(encoding="utf-8").splitlines()[1:]


def test_filters_with_predicates_get_one_row_each(tmp_path: Path) -> None:
    # Missing <b>/<c>, two filters in one field and a nested <active> must not shift values.
    (tmp_path / "p.xml").write_text(_PROFILE, encoding="utf-8")
    f = "//filter[@id='145' or @id='128']"
    xpaths = [
        f + "/a/@fieldconstant",
        f + "/b/@fieldconstant",
        f + "/c/@fieldconstant",
        f + "/ancestor::field[1]/@name",
        f + "/ancestor::node[1]/@name",
        f + "/ancestor::datawizardprofile/active/text()",
    ]
    result, rows = _export(tmp_path, tmp_path / "o.csv", xpaths)
    assert rows == ["p,A1,,,F1,N1,true", "p,A2,1,99,F2,N1,true", "p,A3,2,,F2,N1,true"]
    assert not result.errors
    assert not result.unaligned_files


def test_several_matches_under_one_anchor_are_all_kept(tmp_path: Path) -> None:
    # One <g> with three <x>: three rows; the single <name> repeats on each of them.
    (tmp_path / "a.xml").write_text(
        "<r><g><name>G1</name><x>1</x><x>2</x><x>3</x></g><g><name>G2</name><x>4</x></g>"
        "<g><name>G3</name></g></r>",
        encoding="utf-8",
    )
    result, rows = _export(tmp_path, tmp_path / "o.csv", ["/r/g/name/text()", "/r/g/x/text()"])
    assert rows == ["a,G1,1", "a,G1,2", "a,G1,3", "a,G2,4", "a,G3,"]
    assert result.total_matches == 7  # repeated values are not counted twice
    assert not result.unaligned_files


def test_multi_match_columns_of_different_length_are_kept_and_flagged(tmp_path: Path) -> None:
    (tmp_path / "a.xml").write_text(
        "<r><g><x>1</x><x>2</x><x>3</x><y>a</y><y>b</y></g></r>", encoding="utf-8"
    )
    result, rows = _export(tmp_path, tmp_path / "o.csv", ["/r/g/x/text()", "/r/g/y/text()"])
    assert rows == ["a,1,a", "a,2,b", "a,3,"]
    assert result.unaligned_files == ["a.xml"]
    assert "may not belong together" in summary_text(result)


def test_unanchored_unequal_columns_are_flagged(tmp_path: Path) -> None:
    (tmp_path / "a.xml").write_text("<r><a x='1'/><a x='2'/><b y='3'/></r>", encoding="utf-8")
    result, rows = _export(tmp_path, tmp_path / "o.csv", ["//a/@x", "//b/@y"])
    assert rows == ["a,1,3", "a,2,"]  # positional pairing (unchanged), but now reported
    assert result.unaligned_files == ["a.xml"]
    grouped, _ = _export(tmp_path, tmp_path / "g.csv", ["//a/@x", "//b/@y"], group=True)
    assert not grouped.unaligned_files


def test_profile_overview_with_absolute_paths(tmp_path: Path, profiles_dir: Path) -> None:
    # The "Lobster Profiles with Folder Group" preset: XPaths are evaluated with the root
    # element as context, so they start at "/datawizardprofile", not "./datawizardprofile".
    xpaths = [
        "/datawizardprofile/@name",
        "/datawizardprofile/id/text()",
        "/datawizardprofile/active/text()",
        "/datawizardprofile/path_of_group/text()",
    ]
    out = tmp_path / "out.csv"
    result = run_export(
        _spec(profiles_dir, out, xpaths, ["Profilname", "Profil ID", "Ist Aktiv?", "Group"], False),
        NullReporter(),
        CancellationToken(),
    )
    lines = out.read_text(encoding="utf-8").splitlines()
    assert lines[0] == "Filename,Profilname,Profil ID,Ist Aktiv?,Group"
    assert "Profile_Alpha,Profile_Alpha,101,true,Group/Alpha" in lines
    assert result.files_with_matches >= 2


def test_locked_output_raises_instead_of_hanging(tmp_path: Path, profiles_dir: Path) -> None:
    out = tmp_path / "locked.csv"
    out.write_text("", encoding="utf-8")
    os.chmod(out, stat.S_IREAD)
    try:
        with pytest.raises(OutputFileError):
            run_export(
                _spec(profiles_dir, out, ["//field/@name"], ["F"], False),
                NullReporter(),
                CancellationToken(),
            )
    finally:
        os.chmod(out, stat.S_IWRITE | stat.S_IREAD)


def test_cancel_stops_early(tmp_path: Path) -> None:
    for i in range(200):
        (tmp_path / f"f{i:03}.xml").write_text(f"<r><a id='{i}'/></r>", encoding="utf-8")
    token = CancellationToken()

    class CancelAfterFirst(NullReporter):
        def progress(self, done: int, total: int, text: str = "") -> None:
            token.cancel()

    out = tmp_path / "out.csv"
    result = run_export(_spec(tmp_path, out, ["//a/@id"], ["ID"], False), CancelAfterFirst(), token)
    assert result.cancelled
    assert result.processed_files < 200
    assert "aborted" in summary_text(result)


@pytest.mark.parametrize(
    ("xpaths", "headers", "output", "title"),
    [
        (["//a/@id"], ["ID"], "", "Invalid CSV Output"),
        (["//a/@id"], ["ID"], "out.txt", "CSV Output Path is Invalid"),
        ([], [], "out.csv", "No XPath Expressions"),
        (["//a/@id", "//b/@id"], ["ID"], "out.csv", "Header/XPath Length Mismatch"),
        (["//a/@id", "//b/@id"], ["ID", " "], "out.csv", "Missing CSV Header"),
        (["//a/@id", "//b/@id"], ["ID", "ID "], "out.csv", "Duplicate CSV Headers"),
    ],
)
def test_validation(
    tmp_path: Path, xpaths: list[str], headers: list[str], output: str, title: str
) -> None:
    out = str(tmp_path / output) if output else ""
    with pytest.raises(ValidationError) as info:
        make_spec(str(tmp_path), xpaths, headers, out, False)
    assert info.value.title == title


def test_validation_rejects_missing_folder(tmp_path: Path) -> None:
    with pytest.raises(ValidationError, match="valid XML folder"):
        make_spec(str(tmp_path / "missing"), ["//a"], ["A"], str(tmp_path / "o.csv"), False)


def test_validation_rejects_invalid_xpath(tmp_path: Path) -> None:
    with pytest.raises(InvalidXPathError):
        make_spec(str(tmp_path), ["//a[@"], ["A"], str(tmp_path / "o.csv"), False)


def test_inflight_byte_budget_limits_concurrency(tmp_path: Path, monkeypatch) -> None:
    import threading

    from xmluvation.application import export_xpath_csv

    folder = tmp_path / "xml"
    folder.mkdir()
    for n in range(6):
        (folder / f"f{n}.xml").write_text(f'<r><a id="{n}"/></r>', encoding="utf-8")
    monkeypatch.setattr(export_xpath_csv, "INFLIGHT_BYTES_BUDGET", 1)  # one file at a time
    active = peak = 0
    lock = threading.Lock()
    original = export_xpath_csv._process

    def tracking(*args):  # noqa: ANN002, ANN202
        nonlocal active, peak
        with lock:
            active += 1
            peak = max(peak, active)
        try:
            return original(*args)
        finally:
            with lock:
                active -= 1

    monkeypatch.setattr(export_xpath_csv, "_process", tracking)
    out = tmp_path / "o.csv"
    result = run_export(
        _spec(folder, out, ["//a/@id"], ["ID"], False), NullReporter(), CancellationToken()
    )
    assert peak == 1
    assert result.rows_written == 6
    assert out.read_text(encoding="utf-8").splitlines()[1:] == [f"f{n},{n}" for n in range(6)]


# ---------------------------------------------------------------- Excel copy


def _excel_spec(folder: Path, out: Path, xpaths: list[str], headers: list[str], group: bool):
    return make_spec(str(folder), xpaths, headers, str(out), group, 4, also_excel=True)


def _sheet_rows(path: Path, sheet: str) -> list[list[str]]:
    import openpyxl

    book = openpyxl.load_workbook(path, read_only=True)
    try:
        return [
            ["" if v is None else v for v in row] for row in book[sheet].iter_rows(values_only=True)
        ]
    finally:
        book.close()


def test_excel_is_off_by_default(tmp_path: Path, profiles_dir: Path) -> None:
    out = tmp_path / "out.csv"
    spec = _spec(profiles_dir, out, ["//field/@name"], ["F"], False)
    assert spec.excel_output is None
    result = run_export(spec, NullReporter(), CancellationToken())
    assert result.excel_output is None
    assert not out.with_suffix(".xlsx").exists()
    assert "Excel" not in summary_text(result)


@pytest.mark.parametrize("group", [False, True])
def test_excel_copy_has_the_same_rows_as_the_csv(
    tmp_path: Path, profiles_dir: Path, golden_cases: dict, group: bool
) -> None:
    import csv

    case = golden_cases["export"]["all_filters"]
    out = tmp_path / "out.csv"
    result = run_export(
        _excel_spec(profiles_dir, out, case["xpaths"], case["headers"], group),
        NullReporter(),
        CancellationToken(),
    )
    xlsx = out.with_suffix(".xlsx")
    assert result.excel_output == xlsx
    assert result.excel_sheets == 1
    with out.open(encoding="utf-8", newline="") as handle:
        csv_rows = list(csv.reader(handle))
    assert _sheet_rows(xlsx, "Results") == csv_rows
    assert f"Excel copy saved: {xlsx}" in summary_text(result)


def test_excel_keeps_values_as_text(tmp_path: Path) -> None:
    (tmp_path / "a.xml").write_text("<r><a id='007'/><a id='1.50'/></r>", encoding="utf-8")
    out = tmp_path / "out.csv"
    run_export(
        _excel_spec(tmp_path, out, ["//a/@id"], ["ID"], False), NullReporter(), CancellationToken()
    )
    assert _sheet_rows(out.with_suffix(".xlsx"), "Results") == [
        ["Filename", "ID"],
        ["a", "007"],
        ["a", "1.50"],
    ]


def test_excel_info_and_errors_sheets(tmp_path: Path) -> None:
    (tmp_path / "good.xml").write_text("<r><a id='1'/></r>", encoding="utf-8")
    (tmp_path / "empty.xml").write_text("", encoding="utf-8")
    out = tmp_path / "out.csv"
    result = run_export(
        _excel_spec(tmp_path, out, ["//a/@id", "count(//a)"], ["ID", "As"], False),
        NullReporter(),
        CancellationToken(),
    )
    xlsx = out.with_suffix(".xlsx")
    info = dict((row[0], row[1]) for row in _sheet_rows(xlsx, "Info") if row[0])
    assert info["Status"] == "Completed"
    assert info["Files processed"] == "2 of 2"
    assert info["ID"] == "//a/@id"
    assert info["As Match Count"] == "count(//a)"
    errors = _sheet_rows(xlsx, "Errors")
    assert errors[0] == ["File", "Message"]
    assert [row[0] for row in errors[1:]] == [e.file_name for e in result.errors] == ["empty.xml"]


def test_excel_without_errors_has_no_errors_sheet(tmp_path: Path) -> None:
    import openpyxl

    (tmp_path / "a.xml").write_text("<r><a id='1'/></r>", encoding="utf-8")
    out = tmp_path / "out.csv"
    run_export(
        _excel_spec(tmp_path, out, ["//a/@id"], ["ID"], False), NullReporter(), CancellationToken()
    )
    book = openpyxl.load_workbook(out.with_suffix(".xlsx"), read_only=True)
    assert book.sheetnames == ["Results", "Info"]
    book.close()


def test_excel_continues_on_a_new_sheet_at_the_row_limit(tmp_path: Path, monkeypatch) -> None:
    from xmluvation.infrastructure import excel_report

    monkeypatch.setattr(excel_report, "EXCEL_MAX_ROWS", 3)  # header + 2 rows per sheet
    ids = "".join(f"<a id='{n}'/>" for n in range(5))
    (tmp_path / "a.xml").write_text(f"<r>{ids}</r>", encoding="utf-8")
    out = tmp_path / "out.csv"
    result = run_export(
        _excel_spec(tmp_path, out, ["//a/@id"], ["ID"], False), NullReporter(), CancellationToken()
    )
    xlsx = out.with_suffix(".xlsx")
    assert result.excel_sheets == 3
    assert _sheet_rows(xlsx, "Results") == [["Filename", "ID"], ["a", "0"], ["a", "1"]]
    assert _sheet_rows(xlsx, "Results (2)") == [["Filename", "ID"], ["a", "2"], ["a", "3"]]
    assert _sheet_rows(xlsx, "Results (3)") == [["Filename", "ID"], ["a", "4"]]
    assert "fill 3 sheets" in summary_text(result)


def test_excel_cuts_overlong_cells_and_says_so(tmp_path: Path) -> None:
    long_text = "x" * 40_000
    (tmp_path / "a.xml").write_text(f"<r><a>{long_text}</a></r>", encoding="utf-8")
    out = tmp_path / "out.csv"
    result = run_export(
        _excel_spec(tmp_path, out, ["//a/text()"], ["A"], False),
        NullReporter(),
        CancellationToken(),
    )
    assert result.excel_truncated_cells == 1
    assert len(_sheet_rows(out.with_suffix(".xlsx"), "Results")[1][1]) == 32_767
    assert long_text in out.read_text(encoding="utf-8")  # the CSV keeps the full text
    assert "cut to Excel's limit" in summary_text(result)


def test_locked_excel_output_fails_before_searching(tmp_path: Path, profiles_dir: Path) -> None:
    out = tmp_path / "out.csv"
    xlsx = out.with_suffix(".xlsx")
    xlsx.write_bytes(b"")
    os.chmod(xlsx, stat.S_IREAD)
    try:
        with pytest.raises(OutputFileError):
            run_export(
                _excel_spec(profiles_dir, out, ["//field/@name"], ["F"], False),
                NullReporter(),
                CancellationToken(),
            )
    finally:
        os.chmod(xlsx, stat.S_IWRITE | stat.S_IREAD)


def test_cancelled_export_still_saves_the_excel_copy(tmp_path: Path) -> None:
    for i in range(200):
        (tmp_path / f"f{i:03}.xml").write_text(f"<r><a id='{i}'/></r>", encoding="utf-8")
    token = CancellationToken()

    class CancelAfterFirst(NullReporter):
        def progress(self, done: int, total: int, text: str = "") -> None:
            token.cancel()

    out = tmp_path / "out.csv"
    result = run_export(
        _excel_spec(tmp_path, out, ["//a/@id"], ["ID"], False), CancelAfterFirst(), token
    )
    assert result.cancelled
    xlsx = out.with_suffix(".xlsx")
    rows = _sheet_rows(xlsx, "Results")
    assert len(rows) - 1 == result.rows_written
    info = dict((row[0], row[1]) for row in _sheet_rows(xlsx, "Info") if row[0])
    assert info["Status"] == "Cancelled by user"
