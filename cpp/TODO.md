# C++ port: missing and not working

Status after M0 + M1 (branch `cpp-port`). See [README.md](README.md) for what works.

## Not ported yet (by milestone)

### M2 — XML inspector, builder, presets
- [ ] **Read XML** (`button_read_xml`, disabled): parse a file and show it in the XML preview.
  Files up to the preview limit are pretty-printed; larger files are indexed in streaming
  mode (`xmlTextReader`), keeping at most 1,000 distinct values per tag and attribute.
- [ ] XPath builder comboboxes (tag / value / attribute / attribute value) are never filled,
  so **Build XPath** only works for hand-typed criteria. Typing XPaths by hand works.
- [ ] Ctrl+F search in the XML preview works, but there is nothing to search until Read XML exists.
- [ ] `ConfigStore` (`config.json`: reload on change, atomic save, move a corrupt file aside).
  Use an order-keeping JSON library (nlohmann `ordered_json`), because `QJsonObject`
  sorts keys and would reorder presets.
- [ ] **Paths** and **Presets (autofill)** menus show "Not available in the C++ build yet".
- [ ] Custom paths manager and pre-built XPaths manager windows (`CustomPathsManager.ui`,
  `PreBuiltXPathsManager.ui` are not yet run through `xmluvation_shared_ui`).

### M3 — Table viewer
- [ ] Whole page: column-store table data, lazy loading (`fetchMore`, 2,000 rows at a time),
  sort, quick and column filters (worker thread, 200 ms debounce), column statistics, go to row,
  highlight duplicates, copy as TSV, drag-and-drop files, recent files, "Send to".
- [ ] `DataTableView` is an empty `QTableView` placeholder (frozen leading columns missing).
- [ ] "Export view" to CSV / Excel.

### M4 — CSV tools
- [ ] Convert CSV ↔ Excel / HTML / JSON / Markdown. Decided: **every Excel cell is written as
  text**. Library: libxlsxwriter (table style "Table Style Medium 16", autofilter, width 18,
  sheet name ≤ 31 characters, row/column limits); reading `.xlsx` via OpenXLSX.
- [ ] Split, Compare (CSV diff + report), Columns editor, Profile clean-up.
- [ ] **Hex → decimal** is not connected (`line_edit_hexadecimal`), although it is trivial (`parse_hex`).
- [ ] CSV reader (delimiter detection, BOM/Latin-1 detection, `skipinitialspace`, padding of short rows).
- [ ] "Send result to CSV tools →" only copies the path; the target page does nothing yet.

### M5 — XML tools
- [ ] XSD validation (libxml2 `xmlSchema*`; local `xs:include`/`xs:import` need a
  per-context resource loader, because the export parser refuses all external resources).
- [ ] XML Compare and the side-by-side `DiffView`. It is a placeholder: it has the
  `qproperty-*` color properties but its default colors are arbitrary.
- [ ] Patience diff, plus a port of `difflib.SequenceMatcher` (autojunk included) so the
  results match Python.

### M6 — Packaging
- [ ] `install` target / `qt_generate_deploy_app_script` not tested. Check that the
  libxml2/iconv/zlib DLLs are installed too.
- [ ] No Windows `.rc` file: `XMLuvation.exe` has no icon or version info in Explorer (the
  window icon from the `.ui` works).
- [ ] Equivalent of `building/Nuitka_build.ps1` (release zip / one-folder build).
- [ ] Port `tests/perf/bench_export.py`. A one-off run on 3,000 files took 0.78 s in C++ vs 5.31 s in Python.

## Known issues / not working

- **Shared themes reference missing images**: `dark_theme_qlementine.qss` uses
  `:/images/close.svg`, `undock.svg`, `branch-closed.png` and `branch-open.png`, which are
  not in the repository or the `.qrc`. This affects the Python app too. `tst_mainwindow`
  ignores exactly the two SVG warnings. Fix: add the images or remove the rules.
- **Shutdown can hang**: `~QThreadPool` waits for every running task. Python waits at most
  5 s and then exits. All current tasks honour cancellation, but a task that doesn't would
  block closing the app.
- **Only `std::terminate` is caught**: an exception thrown in a Qt slot or event handler
  ends the app with the "Unexpected error" box. Python's `excepthook` logged it and kept running.
- **Debug preset never built or tested.** Only `release` was built.
- **Running test executables by hand** needs `PATH` to include Qt's `bin` folder,
  `QT_PLUGIN_PATH` set to Qt's `plugins` folder, and `QT_QPA_PLATFORM=offscreen`. ctest sets
  these itself. The reason: windeployqt puts a `Qt6Core.dll` next to the tests in the build folder.
- **Settings shared with Python are untested against real data**: whether the C++ app
  reads the registry values PySide wrote (lists, booleans, `geometry`/`windowState`) has
  not been checked.
- **Windows only so far**: the presets use MSVC (`cl`) and `build.ps1`; Linux/macOS never tried.
- `cpp/` is **not committed** yet.

## Intentional or accepted differences from Python

- libxml2 error messages in the export summary are worded differently (counts and file names are the same).
- Cancelling also stops a file that is still being parsed (Python finished it).
- Folder count with an empty folder field shows nothing (Python counted the current directory).
- Log file is `xmluvation-cpp.log` (next to Python's `xmluvation.log`). Thread names differ.

## Approximations to check if they ever matter

- `py::casefold` adds only the common full case foldings (ß, ligatures, …) on top of
  `QString::toCaseFolded`. This only affects the sort order of exotic file names.
- Comment / processing-instruction / namespace nodes returned by a value XPath are
  formatted close to lxml, but not exactly (lxml prints odd Python reprs there).
- lxml's `XPath(regexp=True)` EXSLT functions (`re:test`, …) are not registered.
- The Latin-1 `CsvWriter` mode replaces characters it can't encode with `?`; Python
  raised an error. It is unused until the M4 CSV tools.

## Test tooling to keep

- The Python ↔ C++ differential test (`difftest.py`, 27 byte-for-byte comparisons) was
  written in a temporary folder. Move it to `cpp/tests/difftest.py` and run it from ctest
  when the Python `.venv` exists.
