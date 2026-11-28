#pragma once

#include <QString>
#include <QStringList>
#include <QWidget>

class QDockWidget;
class QMenu;
class QToolButton;

// The Script panel's title bar: the shown file, a list to pick another
// (▶ the start file, ● unsaved changes), new file, rename/delete, and the
// float and close buttons a custom title bar has to bring itself.
//
// Clicks on the empty part go to the dock, so it still drags and floats on
// a double-click like any panel.
class ScriptTitleBar : public QWidget {
    Q_OBJECT

    public:
        explicit ScriptTitleBar(QDockWidget* dock);

        void set_files(const QStringList& files, const QString& start_file);
        void set_current(const QString& file);
        void set_modified(const QStringList& modified);

        // Without a project there's no folder to make, rename or delete in.
        void set_editable(bool editable);

        QString current() const;

        // For tests: the file picker and the rename/delete button.
        QToolButton* file_button() const;
        QToolButton* more_button() const;

    signals:
        void file_activated(const QString& file);
        void new_requested();
        void rename_requested(const QString& file);
        void delete_requested(const QString& file);

    private:
        void update_files();
        void update_buttons();
        // "▶ main.js", "fx/stars.js ●"
        QString label(const QString& file) const;

        QDockWidget* m_dock;
        QToolButton* m_file = nullptr;
        QMenu* m_file_menu = nullptr;
        QToolButton* m_new = nullptr;
        QToolButton* m_more = nullptr;
        QAction* m_rename = nullptr;
        QAction* m_delete = nullptr;
        QToolButton* m_float = nullptr;
        QToolButton* m_close = nullptr;

        QStringList m_files;
        QStringList m_modified;
        QString m_start;
        QString m_current;
        bool m_editable = true;
};
