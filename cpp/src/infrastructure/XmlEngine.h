#pragma once
// libxml2 adapter: parsing, XPath compilation/evaluation (port of infrastructure/xml_engine.py).
//
// libxml2 is the engine lxml wraps, so recovery of broken files, XPath 1.0 semantics and
// huge-tree handling match the Python application.
//
// Parser policy
// -------------
// * Network access and DTD loading are disabled; only internal entities are expanded
//   (external entities are refused, as with lxml's resolve_entities="internal").
// * The export parser uses recover + huge mode (legacy behaviour): profile exports can be
//   very large, and partially broken files still yield results.
// * CDATA sections become text, as with lxml's default strip_cdata=True.
//
// Threading: call initXmlLibrary() once on the main thread before any worker starts.
// Parsing and evaluation are then safe on any number of threads; compiled XPaths are
// cached per thread (XPathCache), like the Python implementation.

#include "application/Cancellation.h"
#include "domain/Models.h"
#include "domain/Rows.h"

#include <QList>
#include <QString>
#include <QStringList>

namespace xmluvation {

/// Initialise libxml2 for multi-threaded use. Idempotent.
void initXmlLibrary();

/// Throws InvalidXPathError for a syntax error.
void validateXPath(const QString &expression);

struct XmlFileEntry {
    QString path;     ///< absolute path
    QString fileName; ///< name with extension
    qint64 size = 0;
};

/// `*.xml` files directly in `folder` (case-insensitive suffix), sorted like Python's
/// `sorted(files, key=lambda p: (p.name.casefold(), p.name))`.
QList<XmlFileEntry> listXmlFiles(const QString &folder);

qint64 countXmlFiles(const QString &folder);

struct FileOutcome {
    enum class Status { Ok, ParseError, Failed, Skipped };
    Status status = Status::Ok;
    QString failure; ///< message for ParseError / Failed
    QList<Row> rows;
    qint64 totalMatches = 0;
    QStringList errors; ///< per-XPath problems; the file still produced its rows
};

/// Evaluate all XPaths against one file and build its CSV rows.
///
/// XPaths are evaluated with the document's root element as context node. Arbitrary
/// XPath 1.0 needs the whole tree, so the file is parsed completely; the tree is freed
/// before rows are assembled. Never throws: problems are reported in the outcome.
/// Parsing stops early (Status::Skipped) when `token` is cancelled.
FileOutcome evaluateFile(const XmlFileEntry &file, const QStringList &xpaths,
                         const QStringList &headers, bool groupMatches,
                         const QStringList &csvColumnNames, const CancellationToken &token);

/// Normalise text the way `format_match_value` does for strings: Python strip(), then
/// line breaks become spaces. Exposed for tests.
QString normaliseMatchText(const QString &text);

} // namespace xmluvation
