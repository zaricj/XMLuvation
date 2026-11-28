# XMLuvation – C++ / Qt 6 port

A C++20 / Qt 6 port of the Python application in `../src`. It is built from the same
Designer files, style sheets and icons, and it uses the same `QSettings` keys
(`Jovan/XMLuvation`), so the two apps can be run and compared side by side.

## Build

Requirements: Visual Studio 2022+ with the C++ x64 tools, Qt 6.8+ (developed with
6.12.1 msvc2022_64), vcpkg, CMake ≥ 3.25 and Ninja.

```powershell
.\build.ps1                    # release build + all tests
.\build.ps1 -Preset debug      # debug build + tests
.\build.ps1 -NoTests -Run      # build and start the app
```

`build.ps1` loads the MSVC environment and uses `QT_ROOT` (default
`C:\Qt\6.12.1\msvc2022_64`) and `VCPKG_ROOT` (default `C:\vcpkg`). vcpkg installs
libxml2 (with iconv and zlib) from `vcpkg.json`. A post-build step runs windeployqt, so
`build\<preset>\XMLuvation.exe` starts directly.

## Layout

| Path | Contents |
|---|---|
| `src/domain` | Rows, XPath text rules, the XPath builder, and Python str semantics (`PyText`) |
| `src/infrastructure` | libxml2 engine (`XmlEngine`), RFC 4180 `CsvWriter`, `SettingsStore` |
| `src/application` | Export use case (`ExportXPathCsv`), cancellation/progress contract |
| `src/presentation` | `TaskRunner`, themes, ViewModels, widgets, views (main window) |
| `cmake/SharedUi.cmake` | Runs uic on copies of `../src/xmluvation/resources/ui/*.ui`, with Python header paths swapped for C++ ones |
| `tools/export_cli.cpp` | Command-line export used for differential tests against Python |
| `tests/` | Qt Test suites; export tests compare against `../tests/golden` byte for byte |

## Status

| Milestone | Scope | State |
|---|---|---|
| M0 | CMake/vcpkg, shared `.ui`/`.qrc`/`.qss`, themes, settings, logging, window state, exit prompt | done |
| M1 | Domain, libxml2 engine, TaskRunner, export pipeline, Extract page | done |
| M2 | XML inspector + XPath builder lists, presets/paths managers, `config.json` | pending |
| M3 | Table viewer | pending |
| M4 | CSV tools (convert incl. `.xlsx`, split, compare, columns, clean-up, hex) | pending |
| M5 | XML tools (validate, compare, DiffView) | pending |

Pages of pending milestones are shown with their layout and say that they are not ported yet.

## Export behaviour (same as the Python app)

* Files: `*.xml` directly in the folder (suffix case-insensitive), in the Python order
  (`casefold`, then name).
* XPaths are evaluated with the root element as context. libxml2 runs with recover +
  huge mode; only internal entities are expanded, and DTDs, external entities and the
  network are never loaded.
* Columns: `Filename`, then one column per header (`<header> Match Count` for non-value
  XPaths). Rows are positional and filled by column name, so cells never shift.
* CSV: Python `csv` quoting (QUOTE_MINIMAL, `""` escaping, CRLF), UTF-8. **New:**
  delimiter (`,` `;` tab `|`) and an optional UTF-8 BOM (Extract page → "CSV format",
  QSettings `export_csv_delimiter` / `export_csv_bom`). The defaults are comma and no
  BOM, as before.
* Threads: up to `min(cores, 32)` parse jobs, at most `2 × workers` files and 256 MiB of
  XML in flight; rows are written by one thread in file order. Cancelling also stops a
  file that is still being parsed; the CSV keeps every row written so far.
* Wording that differs: libxml2 error messages in the summary (counts and file names
  are the same).
