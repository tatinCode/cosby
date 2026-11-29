#pragma once

#include <QString>
#include <QStringList>

class QSettings;

// What cosby remembers between runs besides the window layout, kept in the
// app's settings: the project that was open, and each project's script tabs.

// The project to open on start; empty for none. Taking it forgets it, so a
// project that can't be opened isn't tried again at every start.
QString take_last_project(QSettings& settings);
void remember_last_project(QSettings& settings, const QString& project_file_path);

struct script_tabs {
    QStringList files;  // in tab order
    QString current;    // the one showing
};

// Empty for a project without saved tabs.
script_tabs load_script_tabs(const QSettings& settings, const QString& project_file_path);

// Saves the tabs of a project. Those of projects not in `keep` (e.g. the
// recent list) are dropped, so the settings don't grow forever.
void save_script_tabs(QSettings& settings, const QString& project_file_path,
                      const script_tabs& tabs, const QStringList& keep);
