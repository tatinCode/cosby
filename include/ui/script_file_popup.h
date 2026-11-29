#pragma once

#include <QFrame>
#include <QSet>
#include <QString>
#include <QStringList>

class QMenu;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

// The Script panel's Files pop-up: every script file in a folder tree, with
// ▶ on the start file, ● on unsaved ones, open tabs in bold and the file
// being shown selected.
//
// Picking a file keeps it open, so several can be opened in a row; moving
// the mouse away doesn't close it either. Esc, a click outside or a click
// on its button does. New, rename and delete close it first, since they ask
// for a name or a yes in a dialog.
class ScriptFilePopup : public QFrame {
    Q_OBJECT

    public:
        // Shown below `anchor`; a click on it closes the pop-up.
        explicit ScriptFilePopup(QWidget* anchor);

        // `files` are paths in the scripts folder, e.g. "fx/stars.js".
        void set_files(const QStringList& files, const QString& start_file);
        void set_open_files(const QStringList& files);
        void set_current(const QString& file);
        void set_modified(const QStringList& files);
        // Without a project nothing can be made, renamed or deleted.
        void set_editable(bool editable);

        void popup();

        // For tests: the tree, and the right-click menu for an item
        // (nullptr: the empty space below the files).
        QTreeWidget* tree() const;
        void fill_menu(QMenu* menu, QTreeWidgetItem* item);

    signals:
        void file_activated(const QString& file);
        // `folder` is where the new file goes, e.g. "fx"; empty for the top.
        void new_requested(const QString& folder);
        void rename_requested(const QString& file);
        void delete_requested(const QString& file);

    protected:
        void mousePressEvent(QMouseEvent* event) override;

    private:
        void rebuild();
        // Text, font and selection, which change without the files changing.
        void update_items();
        void on_clicked(QTreeWidgetItem* item);
        QString label(const QString& file) const;

        QWidget* m_anchor;
        QTreeWidget* m_tree = nullptr;
        QToolButton* m_new = nullptr;

        QStringList m_files;
        QStringList m_open;
        QStringList m_modified;
        QString m_start;
        QString m_current;
        bool m_editable = true;

        // Folders the user folded; the others start open.
        QSet<QString> m_collapsed;
};
