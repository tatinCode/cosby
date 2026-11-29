#pragma once

#include <QString>
#include <QStringList>

#include <optional>

// The script files under `folder` (".js" and ".mjs", in subfolders too),
// relative to it with '/' separators ("fx/stars.js"), sorted. Hidden files
// and folders are skipped.
QStringList list_script_files(const QString& folder);

// A script file's text (UTF-8, "\r\n" read as "\n"); nullopt when it can't
// be read.
std::optional<QString> read_script_text(const QString& path);

// Whether `name` is a script file name: ends in ".js" or ".mjs".
bool is_script_file(const QString& name);

// The order files are listed in: by path, ignoring case ("fx/a.js",
// "Main.js", "zoom.js").
void sort_script_files(QStringList& files);

/**
 * The file a name typed for a new or renamed script stands for, relative to
 * the scripts folder: ".js" is added when it has no script extension, "\"
 * becomes "/" and "./" is dropped ("fx\stars" -> "fx/stars.js").
 *
 * Empty, with `error` set, when the name is empty, leaves the folder, has a
 * hidden part (".x") or a character file names can't have, or is already
 * in `existing`. Case doesn't count there: on Windows and macOS "Stars.js"
 * and "stars.js" are one file.
 */
QString script_file_name(const QString& input, const QStringList& existing, QString* error = nullptr);
