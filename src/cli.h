#pragma once

#include <QStringList>

namespace Cli {
// Returns true if argv selects a headless CLI command (`presets`, `check`, `export`,
// `install-snapkam`, `render`, `skill`, `--help`, `--version`) rather than opening the GUI.
bool isCliInvocation(int argc, char *argv[]);
int run(const QStringList &args, const QString &snapkamDirOverride = {});
}
