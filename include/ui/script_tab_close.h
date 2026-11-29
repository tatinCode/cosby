#pragma once

#include <QMessageBox>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>

class ScriptEditor;
class ScriptTitleBar;

// What closing script tabs needs from the window.
struct script_tab_close_hooks {
    // Asked once, for the closing files with unsaved changes: Save, Discard
    // or Cancel.
    std::function<QMessageBox::StandardButton(const QStringList& modified)> ask;
    // Writes the files; false when one couldn't be saved (and it said why).
    std::function<bool(const QStringList& files)> save;
    // A file's text on disk; nullopt when it isn't there.
    std::function<std::optional<QString>(const QString& file)> disk_text;
};

// Throws away the unsaved changes in `files`: each goes back to its text on
// disk, or goes away when it isn't there (it was only in the editor); the
// start file stays, as it was last saved. When the file being shown goes,
// the next tab is shown.
void discard_script_changes(ScriptEditor& editor, ScriptTitleBar& tabs, const QStringList& files,
                            const std::function<std::optional<QString>(const QString& file)>& disk_text);

// Closes the tabs of `files`, never the last one. Unsaved changes in them
// are saved, or thrown away: the file goes back to what's on disk (a file
// that's only in the editor goes away), or nothing closes on Cancel. When
// the file being shown closes, the next tab is shown.
//
// False when nothing closed: cancelled, a save failed, or only the last tab
// was asked for.
bool close_script_tabs(ScriptEditor& editor, ScriptTitleBar& tabs, const QStringList& files,
                       const script_tab_close_hooks& hooks);
