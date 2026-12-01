#pragma once

#include <QStringList>

class Backend;

// Commands that need no display. `parts open` stays in the window.
int runCli(const QStringList &arguments, Backend &backend);
