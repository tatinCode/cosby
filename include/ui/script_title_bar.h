#pragma once

#include <QString>
#include <QStringList>
#include <QWidget>

class QDockWidget;
class QMenu;
class QTabBar;
class QToolButton;
class ScriptFilePopup;

// The Script panel's title bar: a Files button (the folder tree pop-up), a
// tab for each open file (▶ the start file, ● unsaved changes), + for a new
// file right after them, and the button that pops the editor out into its
// own window or puts it back. Popped out, it can also go full screen (F11).
//
// Tabs only show files; they don't hold them. A closed tab's file is still
// in the project, still runs and is still in the Files pop-up. The window
// decides when tabs close (unsaved changes ask first); the bar asks for it.
// There's always a tab for the current file, so never fewer than one.
//
// Clicks on the empty part go to the dock, so it still drags and floats on
// a double-click like any panel.
class ScriptTitleBar : public QWidget {
    Q_OBJECT

    public:
        explicit ScriptTitleBar(QDockWidget* dock);

        // All script files, sorted. Tabs of files that are gone close.
        void set_files(const QStringList& files, const QString& start_file);
        // The file being shown; it gets a tab (right of the current one)
        // if it has none.
        void set_current(const QString& file);
        void set_modified(const QStringList& modified);

        // Without a project there's no folder to make, rename or delete in.
        void set_editable(bool editable);

        QString current() const;
        QString start_file() const;

        // In tab order.
        QStringList open_files() const;
        // Replaces the tabs (files that don't exist are left out); the
        // current file keeps its tab.
        void set_open_files(const QStringList& files);

        // The tab follows a renamed file, keeping its place.
        void rename_tab(const QString& from, const QString& to);

        // The tab to show once those of `files` are closed: the nearest
        // one to the right of the current tab, else to the left. The
        // current file when it stays open.
        QString tab_after_closing(const QStringList& files) const;
        // Closes the tabs of `files`, except the current file's: show
        // another one first (see tab_after_closing()).
        void close_tabs(const QStringList& files);

        // The file `step` tabs away from the current one, wrapping around.
        QString neighbour(int step) const;

        // Only while the editor is in its own window.
        void toggle_full_screen();
        // Back to the window's normal size, which then is its geometry (so
        // saveState() remembers that one, not the screen's).
        void leave_full_screen();

        // For tests.
        QTabBar* tab_bar() const;
        QToolButton* files_button() const;
        QToolButton* float_button() const;
        QToolButton* new_button() const;
        QToolButton* full_screen_button() const;
        ScriptFilePopup* file_popup() const;
        // The tab's right-click menu.
        void fill_tab_menu(QMenu* menu, int index);

    signals:
        void file_activated(const QString& file);
        // `folder` is where the file goes, e.g. "fx"; empty for the top.
        void new_requested(const QString& folder);
        void rename_requested(const QString& file);
        void delete_requested(const QString& file);
        void close_requested(const QStringList& files);
        // Tabs were opened, closed, moved, or another one is in front.
        void open_files_changed();

    protected:
        bool eventFilter(QObject* watched, QEvent* event) override;

    private:
        int tab_index(const QString& file) const;
        QString tab_file(int index) const;
        // Text, tooltips and close buttons of all tabs; the pop-up too.
        void update_tabs();
        void update_buttons();
        // "▶ main.js", "stars.js ●", "stars.js · fx" when two are open
        QString label(const QString& file) const;

        QDockWidget* m_dock;
        QToolButton* m_files_button = nullptr;
        ScriptFilePopup* m_popup = nullptr;
        QTabBar* m_tabs = nullptr;
        QToolButton* m_new = nullptr;
        QToolButton* m_float = nullptr;
        QToolButton* m_full_screen = nullptr;

        QStringList m_files;
        QStringList m_modified;
        QString m_start;
        QString m_current;
        bool m_editable = true;
};
