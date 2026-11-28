#pragma once

#include <QString>

namespace xmluvation {

inline const QString kAppName = QStringLiteral("XMLuvation");
inline const QString kOrganization = QStringLiteral("Jovan");

#ifdef XMLUVATION_VERSION
inline const QString kAppVersion = QStringLiteral(XMLUVATION_VERSION);
#else
inline const QString kAppVersion = QStringLiteral("dev");
#endif

} // namespace xmluvation
