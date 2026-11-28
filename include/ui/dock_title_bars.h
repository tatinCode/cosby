#pragma once

#include <QList>
#include <QObject>
#include <QPointer>

class QDockWidget;
class QMainWindow;

// Hides the title bar of docks that sit in a tab group: the tab already
// names the panel. Docked on its own or floating, a dock gets its title bar
// back, to drag it and float or close it. (Tabs can be dragged out too; that
// needs QMainWindow::GroupedDragging.)
class DockTitleBars : public QObject {
    Q_OBJECT

    public:
        // Only `docks` are changed; tabs with other docks count too.
        DockTitleBars(QMainWindow* window, const QList<QDockWidget*>& docks);

        // Checks again (Qt has no signal for every change, e.g. after
        // restoreState()).
        void update();

        bool has_title_bar(const QDockWidget* dock) const;

    private:
        bool is_tabbed(const QDockWidget* dock) const;
        void schedule_update();

        QMainWindow* m_window;
        QList<QPointer<QDockWidget>> m_docks;
        bool m_update_pending = false;
};
