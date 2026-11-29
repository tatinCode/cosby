#pragma once

#include <QHash>
#include <QString>
#include <QStringList>

class ScriptEditor;
class ScriptTitleBar;

// Keeps the editor's files in line with the scripts folder while other
// programs (another editor, git, ...) change it.
//
// A file changed on disk comes in when it has no unsaved changes here; when
// it has some, both versions are kept and the change is reported once, so
// the user decides when saving. Files added on disk come in too; those
// deleted there go, unless they have unsaved changes (saving puts them back)
// or are the start file.
class ScriptDiskSync {
    public:
        struct changes {
            QStringList added;
            QStringList removed;
            QStringList reloaded;
            // Changed on disk and here; each change is reported only once.
            QStringList conflicts;

            // Whether what runs is different now.
            bool any() const;
        };

        changes update(ScriptEditor& editor, ScriptTitleBar& tabs, const QString& folder, const QString& start_file);

        // Those of `files` whose text on disk isn't the one the editor last
        // loaded or saved: saving them would write over someone's changes.
        static QStringList changed_on_disk(const ScriptEditor& editor, const QString& folder, const QStringList& files);

        // Another project: nothing reported yet.
        void clear();

    private:
        // file -> its text on disk when the conflict was reported
        QHash<QString, QString> m_reported;
};
