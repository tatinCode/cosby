#pragma once

#include <QHash>
#include <QObject>

class QDockWidget;
class QMainWindow;

// Holds a dock at a fixed height while it's in front, e.g. the compact
// timeline, which has nothing to show in more room.
//
// Docks in a tab group share one height, so the lock only applies while
// this dock's tab is the one showing. When another tab comes to the front
// (or the lock is lifted), the panel gets back the height it last had while
// free, and the user can resize it as usual.
//
// Changes wait until the mouse button is up: a tab pressed on a panel that
// then grows would jump away from the cursor, and Qt takes that for a drag.
class DockHeightLock : public QObject {
    Q_OBJECT

    public:
        // Create it once the window's docks exist: it watches all of them.
        DockHeightLock(QMainWindow* window, QDockWidget* dock);

        // The dock's content height while locked; 0 lifts the lock.
        void set_height(int height);
        int height() const;

        // Whether the lock holds right now.
        bool is_locked() const;

        // The panel's height while free, as QMainWindow::resizeDocks() takes
        // it (title bar and a group's tab bar included); 0 when unknown.
        // Saved across restarts by the window.
        int free_height() const;
        void set_free_height(int height);

        // Checks again where the dock is (Qt has no signal for every
        // change, e.g. after restoreState()).
        void update();

    protected:
        bool eventFilter(QObject* watched, QEvent* event) override;

    private:
        // This dock, or one tabbed with it.
        bool in_group(const QObject* dock) const;
        // The dock of the group whose tab is showing; nullptr when none is.
        QDockWidget* front() const;
        bool is_shown(const QDockWidget* dock) const;
        // The group's tab bar, which resizeDocks() counts as part of the
        // dock's height; 0 without one.
        int tab_bar_height(const QDockWidget* dock) const;

        void schedule_update();
        // Holds off update() until no mouse button is down.
        void wait_for_release();
        void lock();
        void unlock();
        void restore_free_height();

        QMainWindow* m_window;
        QDockWidget* m_dock;

        // From visibilityChanged(): a dock behind another tab is moved out
        // of sight, not hidden, so isVisible() can't tell.
        QHash<const QDockWidget*, bool> m_shown;

        int m_height = 0;
        int m_free_height = 0;
        bool m_locked = false;
        // Unlocked while nothing was showing: give the height back once
        // something is.
        bool m_restore_pending = false;
        bool m_update_pending = false;
        bool m_waiting_for_release = false;

        // The content's own limits, to put back.
        int m_min_height = 0;
        int m_max_height = 0;
};
