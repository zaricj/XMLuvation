#include "infrastructure/XmlEngine.h"

#include "domain/Errors.h"
#include "domain/PyText.h"
#include "domain/XPathText.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QLoggingCategory>

#include <libxml/parser.h>
#include <libxml/tree.h>
#include <libxml/xmlerror.h>
#include <libxml/xpath.h>
#include <libxml/xpathInternals.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

static_assert(LIBXML_VERSION >= 21400, "XMLuvation needs libxml2 2.14 or newer");

Q_LOGGING_CATEGORY(lcXml, "xmluvation.xml")

namespace xmluvation {

namespace {

// ------------------------------------------------------------------------- helpers

QString fromXml(const xmlChar *text)
{
    return text ? QString::fromUtf8(reinterpret_cast<const char *>(text)) : QString();
}

/// "message, line L, column C" like lxml's XMLSyntaxError text.
QString describeError(const xmlError *error)
{
    if (error == nullptr || error->message == nullptr)
        return QStringLiteral("unknown error");
    QString message = QString::fromUtf8(error->message).trimmed();
    if (error->line > 0)
        message += QStringLiteral(", line %1, column %2").arg(error->line).arg(error->int2);
    return message;
}

void ignoreErrors(void *, const xmlError *) {}

/// Collects the last error of an XPath context without printing it.
void rememberXPathError(void *data, const xmlError *error)
{
    auto *target = static_cast<QString *>(data);
    if (error && error->message)
        *target = QString::fromUtf8(error->message).trimmed();
}

xmlParserErrors refuseResource(void *, const char *url, const char *, xmlResourceType type,
                               xmlParserInputFlags, xmlParserInput **out)
{
    // Only the main document is read (through our own I/O callbacks); DTDs, external
    // entities and XIncludes are never loaded, from disk or from the network.
    Q_UNUSED(url);
    Q_UNUSED(type);
    *out = nullptr;
    return XML_IO_EACCES;
}

struct DocDeleter {
    void operator()(xmlDoc *doc) const noexcept { xmlFreeDoc(doc); }
};
using DocPtr = std::unique_ptr<xmlDoc, DocDeleter>;

struct ParserCtxtDeleter {
    void operator()(xmlParserCtxt *ctxt) const noexcept { xmlFreeParserCtxt(ctxt); }
};

struct XPathCtxtDeleter {
    void operator()(xmlXPathContext *ctxt) const noexcept { xmlXPathFreeContext(ctxt); }
};
using XPathCtxtPtr = std::unique_ptr<xmlXPathContext, XPathCtxtDeleter>;

struct XPathObjDeleter {
    void operator()(xmlXPathObject *obj) const noexcept { xmlXPathFreeObject(obj); }
};
using XPathObjPtr = std::unique_ptr<xmlXPathObject, XPathObjDeleter>;

struct CompExprDeleter {
    void operator()(xmlXPathCompExpr *comp) const noexcept { xmlXPathFreeCompExpr(comp); }
};
using CompExprPtr = std::unique_ptr<xmlXPathCompExpr, CompExprDeleter>;

// ------------------------------------------------------------------------- XPath compile

struct CompileResult {
    CompExprPtr comp;
    QString error;
};

CompileResult compile(const QString &expression)
{
    CompileResult result;
    XPathCtxtPtr ctxt(xmlXPathNewContext(nullptr));
    if (!ctxt) {
        result.error = QStringLiteral("out of memory");
        return result;
    }
    xmlXPathSetErrorHandler(ctxt.get(), rememberXPathError, &result.error);
    const QByteArray utf8 = expression.toUtf8();
    result.comp.reset(xmlXPathCtxtCompile(ctxt.get(), reinterpret_cast<const xmlChar *>(utf8.constData())));
    if (!result.comp && result.error.isEmpty())
        result.error = QStringLiteral("Invalid expression");
    return result;
}

/// Compiled XPaths, cached per thread (compile once per worker, not once per file).
/// Threads of the export's pool end with the export, which frees their cache.
class ThreadXPathCache {
public:
    /// nullptr and `error` set if the expression does not compile.
    xmlXPathCompExpr *get(const QString &expression, QString *error)
    {
        auto it = m_cache.find(expression);
        if (it == m_cache.end()) {
            CompileResult compiled = compile(expression);
            if (!compiled.comp) {
                if (error)
                    *error = compiled.error;
                return nullptr;
            }
            it = m_cache.emplace(expression, std::move(compiled.comp)).first;
        }
        return it->second.get();
    }

private:
    struct Hash {
        size_t operator()(const QString &s) const noexcept { return qHash(s); }
    };
    std::unordered_map<QString, CompExprPtr, Hash> m_cache;
};

ThreadXPathCache &threadCache()
{
    thread_local ThreadXPathCache cache;
    return cache;
}

// ------------------------------------------------------------------------- parsing

struct ReadContext {
    QFile *file;
    const CancellationToken *token;
    bool cancelled = false;
};

int readCallback(void *context, char *buffer, int len)
{
    auto *ctx = static_cast<ReadContext *>(context);
    if (ctx->token->cancelled()) {
        ctx->cancelled = true;
        return -1; // aborts the parse; the outcome is discarded anyway
    }
    const qint64 n = ctx->file->read(buffer, len);
    return n < 0 ? -1 : static_cast<int>(n);
}

int closeCallback(void *) { return 0; }

constexpr int kExportParseOptions = XML_PARSE_RECOVER | XML_PARSE_NOENT | XML_PARSE_NONET
    | XML_PARSE_NO_XXE | XML_PARSE_NOCDATA | XML_PARSE_HUGE | XML_PARSE_COMPACT
    | XML_PARSE_BIG_LINES | XML_PARSE_NO_SYS_CATALOG;

struct ParseResult {
    DocPtr doc;
    bool cancelled = false;
    QString error;
};

ParseResult parseForExport(const XmlFileEntry &entry, const CancellationToken &token)
{
    ParseResult result;
    QFile file(entry.path);
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("%1: Error reading file '%2': %3")
                           .arg(entry.fileName, QDir::toNativeSeparators(entry.path), file.errorString());
        return result;
    }
    std::unique_ptr<xmlParserCtxt, ParserCtxtDeleter> ctxt(xmlNewParserCtxt());
    if (!ctxt) {
        result.error = entry.fileName + QStringLiteral(": out of memory");
        return result;
    }
    xmlCtxtSetErrorHandler(ctxt.get(), ignoreErrors, nullptr);
    xmlCtxtSetResourceLoader(ctxt.get(), refuseResource, nullptr);

    ReadContext io{&file, &token};
    const QByteArray url = entry.path.toUtf8();
    result.doc.reset(xmlCtxtReadIO(ctxt.get(), readCallback, closeCallback, &io, url.constData(),
                                   nullptr, kExportParseOptions));
    result.cancelled = io.cancelled;
    if (result.cancelled) {
        result.doc.reset();
        return result;
    }
    if (!result.doc || xmlDocGetRootElement(result.doc.get()) == nullptr) {
        const xmlError *error = xmlCtxtGetLastError(ctxt.get());
        result.error = entry.fileName + QStringLiteral(": ")
            + (error && error->message ? describeError(error) : QStringLiteral("document is empty"));
        result.doc.reset();
    }
    return result;
}

// ------------------------------------------------------------------------- result values

/// Python repr() of a str (enough for messages).
QString pyRepr(const QString &text)
{
    const bool useDouble = text.contains(u'\'') && !text.contains(u'"');
    const QChar quote = useDouble ? u'"' : u'\'';
    QString out(quote);
    for (QChar ch : text) {
        if (ch == u'\\')
            out += QStringLiteral("\\\\");
        else if (ch == quote)
            out += QStringLiteral("\\") + ch;
        else if (ch == u'\n')
            out += QStringLiteral("\\n");
        else if (ch == u'\r')
            out += QStringLiteral("\\r");
        else if (ch == u'\t')
            out += QStringLiteral("\\t");
        else
            out += ch;
    }
    out += quote;
    return out;
}

/// lxml's tag text: "{namespace-uri}local" or "local".
QString elementTag(const xmlNode *node)
{
    const QString local = fromXml(node->name);
    if (node->ns && node->ns->href)
        return u'{' + fromXml(node->ns->href) + u'}' + local;
    return local;
}

/// lxml's `_Element.text`: the text and CDATA nodes before the first other child.
/// nullopt when there is none (Python `None`).
std::optional<QString> leadingText(const xmlNode *node)
{
    std::optional<QString> text;
    for (const xmlNode *child = node->children; child; child = child->next) {
        if (child->type == XML_TEXT_NODE || child->type == XML_CDATA_SECTION_NODE) {
            if (!text)
                text = QString();
            *text += fromXml(child->content);
        } else if (child->type == XML_XINCLUDE_START || child->type == XML_XINCLUDE_END) {
            continue;
        } else {
            break;
        }
    }
    return text;
}

QString nodeContent(const xmlNode *node)
{
    xmlChar *content = xmlNodeGetContent(node);
    QString text = fromXml(content);
    xmlFree(content);
    return text;
}

/// One item of an XPath node-set as lxml (smart_strings=False) returns it, then
/// formatted like `format_match_value`.
QString formatNode(const xmlNode *node)
{
    switch (node->type) {
    case XML_ATTRIBUTE_NODE:
    case XML_TEXT_NODE:
    case XML_CDATA_SECTION_NODE:
        return normaliseMatchText(nodeContent(node)); // lxml returns these as str
    case XML_ELEMENT_NODE: {
        // `elif getattr(match, "text", None): value = match.text.strip()` - a
        // whitespace-only text is truthy and becomes "", it does not fall back to <tag>.
        const std::optional<QString> text = leadingText(node);
        if (text && !text->isEmpty())
            return normaliseMatchText(*text);
        return u'<' + elementTag(node) + u'>';
    }
    case XML_COMMENT_NODE:
    case XML_PI_NODE: {
        const QString text = fromXml(node->content);
        return text.isEmpty() ? QString() : normaliseMatchText(text);
    }
    case XML_NAMESPACE_DECL: {
        // lxml returns (prefix, uri) tuples for namespace nodes.
        const auto *ns = reinterpret_cast<const xmlNs *>(node);
        const QString prefix = ns->prefix ? pyRepr(fromXml(ns->prefix)) : QStringLiteral("None");
        return QStringLiteral("(%1, %2)").arg(prefix, pyRepr(fromXml(ns->href)));
    }
    default:
        return {};
    }
}

/// A non-node-set result as `format_match_value` formats it.
QString formatScalar(const xmlXPathObject *obj)
{
    switch (obj->type) {
    case XPATH_BOOLEAN:
        return obj->boolval ? QStringLiteral("True") : QStringLiteral("False");
    case XPATH_NUMBER:
        return py::floatRepr(obj->floatval);
    case XPATH_STRING:
        return normaliseMatchText(fromXml(obj->stringval));
    default:
        return {};
    }
}

bool isNodeSet(const xmlXPathObject *obj)
{
    return obj->type == XPATH_NODESET || obj->type == XPATH_XSLT_TREE;
}

int nodeCount(const xmlXPathObject *obj)
{
    return obj->nodesetval ? obj->nodesetval->nodeNr : 0;
}

class Evaluator {
public:
    Evaluator(xmlDoc *doc, QStringList *errors) : m_ctxt(xmlXPathNewContext(doc)), m_errors(errors)
    {
        if (m_ctxt)
            xmlXPathSetErrorHandler(m_ctxt.get(), rememberXPathError, &m_lastError);
    }

    /// Evaluate `expression` with `context` as context node. nullptr on failure (the
    /// problem is recorded, like `_evaluate` in Python which returns []).
    XPathObjPtr eval(const QString &expression, xmlNode *context)
    {
        if (!m_ctxt) {
            m_errors->append(QStringLiteral("XPath '%1' failed: out of memory").arg(expression));
            return nullptr;
        }
        QString compileError;
        xmlXPathCompExpr *comp = threadCache().get(expression, &compileError);
        if (!comp) {
            m_errors->append(QStringLiteral("XPath '%1' failed: %2").arg(expression, compileError));
            return nullptr;
        }
        m_lastError.clear();
        m_ctxt->node = context;
        XPathObjPtr result(xmlXPathCompiledEval(comp, m_ctxt.get()));
        if (!result) {
            const QString detail = m_lastError.isEmpty() ? QStringLiteral("evaluation failed") : m_lastError;
            m_errors->append(QStringLiteral("XPath '%1' failed: %2").arg(expression, detail));
        }
        return result;
    }

private:
    XPathCtxtPtr m_ctxt;
    QStringList *m_errors;
    QString m_lastError;
};

/// `_match_count`: number of matches of a non-value XPath.
qint64 matchCount(const xmlXPathObject *obj, const QString &xpath, QStringList *errors)
{
    if (isNodeSet(obj))
        return nodeCount(obj);
    if (obj->type == XPATH_BOOLEAN)
        return obj->boolval ? 1 : 0;
    if (obj->type == XPATH_NUMBER && std::isfinite(obj->floatval)
        && std::floor(obj->floatval) == obj->floatval && obj->floatval >= 0)
        return static_cast<qint64>(obj->floatval); // e.g. count(...)
    QString shown;
    if (obj->type == XPATH_STRING)
        shown = pyRepr(fromXml(obj->stringval));
    else if (obj->type == XPATH_NUMBER)
        shown = py::floatRepr(obj->floatval);
    else
        shown = QStringLiteral("None");
    errors->append(QStringLiteral("XPath '%1' returned a single value (%2); "
                                  "end it with /text() or /@attribute to export values")
                       .arg(xpath, shown));
    return 0;
}

QList<ColumnValues> evaluateColumns(xmlDoc *doc, const QStringList &xpaths, const QStringList &headers,
                                    bool groupMatches, QStringList *errors)
{
    xmlNode *root = xmlDocGetRootElement(doc);
    Evaluator evaluator(doc, errors);

    QList<xmlNode *> rowElements;
    QHash<QString, QString> relative;
    if (!groupMatches) {
        QStringList valueXPaths;
        for (const QString &x : xpaths)
            if (isValueXPath(x))
                valueXPaths.append(x);
        if (const auto anchor = findRowAnchor(valueXPaths)) {
            if (XPathObjPtr found = evaluator.eval(anchor->anchor, root)) {
                if (isNodeSet(found.get()) && found->nodesetval) {
                    for (int i = 0; i < found->nodesetval->nodeNr; ++i)
                        rowElements.append(found->nodesetval->nodeTab[i]);
                }
            }
            relative = anchor->relative;
        }
    }

    QList<ColumnValues> columns;
    columns.reserve(xpaths.size());
    for (qsizetype i = 0; i < xpaths.size(); ++i) {
        const QString &xpath = xpaths[i];
        ColumnValues column;
        column.header = headers[i];
        if (isValueXPath(xpath)) {
            column.isValueColumn = true;
            if (!rowElements.isEmpty() && relative.contains(xpath)) {
                const QString rel = relative.value(xpath);
                for (xmlNode *element : std::as_const(rowElements)) {
                    QString value;
                    XPathObjPtr found = evaluator.eval(rel, element);
                    if (found) {
                        if (isNodeSet(found.get())) {
                            if (nodeCount(found.get()) > 0)
                                value = formatNode(found->nodesetval->nodeTab[0]);
                        } else {
                            // `found[0]` on a scalar: a str gives its first character.
                            const QString scalar = formatScalar(found.get());
                            value = scalar;
                        }
                    }
                    column.values.append(value);
                }
                column.matchTotal = std::count_if(column.values.cbegin(), column.values.cend(),
                                                  [](const QString &v) { return !v.isEmpty(); });
            } else {
                if (XPathObjPtr matches = evaluator.eval(xpath, root)) {
                    if (isNodeSet(matches.get())) {
                        const int n = nodeCount(matches.get());
                        column.values.reserve(n);
                        for (int k = 0; k < n; ++k)
                            column.values.append(formatNode(matches->nodesetval->nodeTab[k]));
                    } else {
                        column.values.append(formatScalar(matches.get()));
                    }
                }
                column.matchTotal = column.values.size();
            }
        } else {
            column.isValueColumn = false;
            if (XPathObjPtr matches = evaluator.eval(xpath, root))
                column.matchTotal = matchCount(matches.get(), xpath, errors);
        }
        columns.append(std::move(column));
    }
    return columns;
}

bool isXmlFileName(const QString &fileName)
{
    return py::pathSuffix(fileName).compare(QStringLiteral(".xml"), Qt::CaseInsensitive) == 0;
}

} // namespace

// ------------------------------------------------------------------------- public API

void initXmlLibrary()
{
    static std::once_flag once;
    std::call_once(once, [] { xmlInitParser(); });
}

void validateXPath(const QString &expression)
{
    initXmlLibrary();
    CompileResult compiled = compile(expression);
    if (!compiled.comp)
        throw InvalidXPathError(expression, compiled.error);
}

QString normaliseMatchText(const QString &text)
{
    QString value = py::strip(text);
    if (value.contains(u'\n') || value.contains(u'\r')) {
        value.replace(QStringLiteral("\r\n"), QStringLiteral(" "));
        value.replace(u'\n', u' ');
        value.replace(u'\r', u' ');
    }
    return value;
}

QList<XmlFileEntry> listXmlFiles(const QString &folder)
{
    QList<XmlFileEntry> files;
    QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::System);
    while (it.hasNext()) {
        it.next();
        const QFileInfo info = it.fileInfo();
        if (!isXmlFileName(info.fileName()) || !info.isFile())
            continue;
        files.append({info.absoluteFilePath(), info.fileName(), info.size()});
    }
    // Python: sorted(files, key=lambda p: (p.name.casefold(), p.name))
    QList<std::pair<QString, qsizetype>> keys;
    keys.reserve(files.size());
    for (qsizetype i = 0; i < files.size(); ++i)
        keys.append({py::casefold(files[i].fileName), i});
    std::sort(keys.begin(), keys.end(), [&](const auto &a, const auto &b) {
        if (const int c = py::compareCodePoints(a.first, b.first))
            return c < 0;
        return py::compareCodePoints(files[a.second].fileName, files[b.second].fileName) < 0;
    });
    QList<XmlFileEntry> sorted;
    sorted.reserve(files.size());
    for (const auto &key : keys)
        sorted.append(files[key.second]);
    return sorted;
}

qint64 countXmlFiles(const QString &folder)
{
    qint64 count = 0;
    QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::System);
    while (it.hasNext()) {
        it.next();
        if (isXmlFileName(it.fileName()) && it.fileInfo().isFile())
            ++count;
    }
    return count;
}

FileOutcome evaluateFile(const XmlFileEntry &file, const QStringList &xpaths,
                         const QStringList &headers, bool groupMatches,
                         const QStringList &csvColumnNames, const CancellationToken &token)
{
    FileOutcome outcome;
    try {
        if (token.cancelled()) {
            outcome.status = FileOutcome::Status::Skipped;
            return outcome;
        }
        ParseResult parsed = parseForExport(file, token);
        if (parsed.cancelled) {
            outcome.status = FileOutcome::Status::Skipped;
            return outcome;
        }
        if (!parsed.doc) {
            outcome.status = FileOutcome::Status::ParseError;
            outcome.failure = parsed.error;
            return outcome;
        }
        QList<ColumnValues> columns =
            evaluateColumns(parsed.doc.get(), xpaths, headers, groupMatches, &outcome.errors);
        parsed.doc.reset(); // values are plain strings: free the tree before building rows
        BuiltRows built = buildRows(py::pathStem(file.fileName), columns, groupMatches, csvColumnNames);
        outcome.rows = std::move(built.rows);
        outcome.totalMatches = built.totalMatches;
    } catch (const std::bad_alloc &) {
        outcome = {};
        outcome.status = FileOutcome::Status::Failed;
        outcome.failure = QStringLiteral("MemoryError: not enough memory to process the file");
    } catch (const std::exception &e) {
        outcome = {};
        outcome.status = FileOutcome::Status::Failed;
        outcome.failure = QStringLiteral("Error: ") + QString::fromUtf8(e.what());
    }
    if (outcome.status == FileOutcome::Status::Failed)
        qCWarning(lcXml) << "Unexpected error while processing" << file.path << outcome.failure;
    return outcome;
}

} // namespace xmluvation
