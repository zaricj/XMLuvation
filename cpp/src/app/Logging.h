#pragma once
// File logging (port of app/bootstrap.py: configure_logging / install_excepthook).
//
// Messages go to <AppLocalData>/logs/xmluvation-cpp.log (rotated at 1 MB, 3 backups) in
// the Python format "time LEVEL thread category: message". The Python application logs
// to xmluvation.log in the same folder; separate files keep side-by-side runs apart.

#include <QString>

namespace xmluvation {

/// Install the Qt message handler. Returns the log file path ("" if it cannot be written).
QString configureLogging();

/// Log and show unexpected exceptions (std::terminate) before the process ends.
void installTerminateHandler(const QString &logFile);

} // namespace xmluvation
