#pragma once

#include <QList>
#include <Qt>

class QDockWidget;
class QMainWindow;

// Keeps `docks` together as tabs in `area`, where the user can't move them:
// no dragging, no floating, only closing (tabs can still be reordered).
// Call it again after restoreState(): an older saved layout may have them
// floating or apart. Closed docks stay closed.
void pin_dock_group(QMainWindow* window, const QList<QDockWidget*>& docks, Qt::DockWidgetArea area);
