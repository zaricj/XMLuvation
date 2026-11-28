#include "presentation/viewmodels/XPathWorkspaceViewModel.h"

#include "domain/Errors.h"
#include "domain/XPathBuild.h"
#include "domain/XPathText.h"
#include "infrastructure/XmlEngine.h"

namespace xmluvation {

XPathWorkspaceViewModel::XPathWorkspaceViewModel(SettingsStore &settings, QObject *parent)
    : ViewModel(parent), m_settings(settings), m_recent(settings.recentXPathExpressions())
{
}

void XPathWorkspaceViewModel::setExpressions(const QStringList &expressions)
{
    m_expressions = expressions;
    Q_EMIT expressionsChanged(m_expressions);
}

void XPathWorkspaceViewModel::setHeaders(const QString &text)
{
    m_headersText = text;
    Q_EMIT headersTextChanged(text);
}

QString XPathWorkspaceViewModel::buildExpression(const BuildCriteria &criteria)
{
    const QString xpath = buildXPath(criteria);
    if (!xpath.isEmpty())
        Q_EMIT logAppended(QStringLiteral("Built XPath: %1").arg(xpath));
    else
        Q_EMIT logAppended(QStringLiteral("No XPath expression built, select at least a tag name."));
    Q_EMIT expressionInputChanged(xpath);
    return xpath;
}

bool XPathWorkspaceViewModel::addExpressions(const QString &text, const std::optional<BuildCriteria> &criteria)
{
    const QStringList candidates = smartSplit(text);
    if (candidates.isEmpty()) {
        info(QStringLiteral("Empty XPath"), QStringLiteral("Please enter a XPath expression."));
        return false;
    }
    QStringList duplicates;
    for (const QString &c : candidates)
        if (m_expressions.contains(c) && !duplicates.contains(c))
            duplicates.append(c);
    for (qsizetype i = 0; i < candidates.size(); ++i)
        if (candidates.mid(0, i).contains(candidates[i]) && !duplicates.contains(candidates[i]))
            duplicates.append(candidates[i]);
    if (!duplicates.isEmpty()) {
        info(QStringLiteral("Duplicate XPath Expression"),
             QStringLiteral("Cannot add duplicate XPath expression:\n") + duplicates.join(u'\n'));
        return false;
    }
    for (const QString &candidate : candidates) {
        try {
            validateXPath(candidate);
        } catch (const AppError &e) {
            Q_EMIT logAppended(QStringLiteral("XPath syntax is invalid"));
            warning(e.title(), e.message());
            return false;
        }
    }

    const QStringList existing = parseHeaders(m_headersText);
    const std::optional<BuildCriteria> useCriteria = candidates.size() == 1 ? criteria : std::nullopt;
    QStringList newHeaders;
    for (const QString &candidate : candidates) {
        newHeaders.append(generateHeader(candidate, useCriteria, existing + newHeaders));
        addRecent(candidate);
    }
    setExpressions(m_expressions + candidates);
    const QString joined = newHeaders.join(QStringLiteral(", "));
    setHeaders(m_headersText.isEmpty() ? joined : m_headersText + QStringLiteral(", ") + joined);
    Q_EMIT expressionInputChanged(QString());
    return true;
}

void XPathWorkspaceViewModel::removeAt(int row)
{
    if (row < 0 || row >= m_expressions.size()) {
        Q_EMIT logAppended(QStringLiteral("No item selected to delete."));
        return;
    }
    const QString removed = m_expressions[row];
    QStringList remaining = m_expressions;
    remaining.removeAt(row);
    setExpressions(remaining);
    Q_EMIT logAppended(QStringLiteral("Removed item: %1 at row %2").arg(removed).arg(row));
}

void XPathWorkspaceViewModel::removeAll()
{
    if (m_expressions.isEmpty()) {
        Q_EMIT logReplaced(QStringLiteral("No items to delete in list."));
        return;
    }
    setExpressions({});
    Q_EMIT logReplaced(QStringLiteral("Deleted all items from the list."));
    if (m_headersText.size() > 1)
        setHeaders(QString());
}

void XPathWorkspaceViewModel::applyPreset(const XPathPreset &preset)
{
    setExpressions(preset.xpaths);
    setHeaders(preset.headers.join(QStringLiteral(", ")));
}

void XPathWorkspaceViewModel::useRecent(const QString &expression)
{
    Q_EMIT expressionInputChanged(expression);
}

void XPathWorkspaceViewModel::clearRecent()
{
    m_recent.clear();
    m_settings.setRecentXPathExpressions({});
    Q_EMIT recentChanged({});
    Q_EMIT logReplaced(QStringLiteral("Cleared recent XPath expressions."));
}

void XPathWorkspaceViewModel::addRecent(const QString &expression)
{
    if (m_recent.contains(expression))
        return;
    m_recent.prepend(expression);
    m_recent = m_recent.mid(0, kMaxRecentExpressions);
    m_settings.setRecentXPathExpressions(m_recent);
    Q_EMIT recentChanged(m_recent);
}

} // namespace xmluvation
