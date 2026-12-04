#pragma once

#include "core/scene.h"
#include "core/text_image.h"

#include <QImage>
#include <QString>
#include <QStringList>

#include <optional>

// The images of text sprites, in the project's generated/ folder (see
// generated_folder_name in asset_paths.h), under this path. It's the path the .osb uses, so
// exporting copies them to the same place in the beatmap folder.
inline constexpr const char* text_image_folder = "sb/text";

/**
 * Where a text's image goes: "sb/text/hello-world-3f9a1c2b.png". The name
 * starts with the text (letters and digits, lowercase, at most 24) so it's
 * recognisable, and ends with a code for the text and everything in
 * `style_key`, so the same text in the same style always gets the same file
 * and anything else gets another.
 */
QString text_image_path(const QString& text, const QString& style_key);

// Everything that changes how a text looks, for text_image_path().
// `font_identity` tells font files apart (loaded_font::identity); empty
// for installed fonts.
QString text_style_key(const text_style& style, const QString& font_identity);

// Writes the image to `generated_folder`/`path`, all at once. False, with
// `error` set, when it can't.
bool write_text_image(const QString& generated_folder, const QString& path, const QImage& image, QString* error);

// Deletes the images in generated/sb/text that no sprite of `sc` uses, so
// the folder only holds what the last run made. Nothing outside it is touched.
void remove_unused_text_images(const QString& generated_folder, const scene& sc);

// A font file the script names, loaded once per version of the file.
struct loaded_font{
    QString family;
    QString identity;       // for text_style_key(): a code for the file's contents
};

// nullopt, with `error` set, when the file isn't a font Qt can read.
std::optional<loaded_font> load_font_file(const QString& file, QString* error);

// True when `font` names a file ("fonts/x.ttf") rather than an installed
// family ("Arial").
bool is_font_file_name(const QString& font);

// The font files in `folders` and their subfolders, relative to the folder
// they're in: suggestions for a font that isn't found.
QStringList font_files(const QStringList& folders);
