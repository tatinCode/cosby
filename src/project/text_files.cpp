#include "project/text_files.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHash>
#include <QSaveFile>
#include <QSet>

#include <algorithm>

namespace {
    constexpr qsizetype max_name_start = 24;

    // "Hello, World!" -> "hello-world"; "text" when nothing's left (e.g. "♪", "こんにちは").
    QString name_start(const QString& text){
        QString name;

        for(const QChar c : text.toLower()){
            if((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')){
                name += c;
            }
            else if(!name.isEmpty() && !name.endsWith('-')){
                name += '-';
            }

            if(name.size() >= max_name_start){
                break;
            }
        }

        while(name.endsWith('-')){
            name.chop(1);
        }

        return name.isEmpty() ? QStringLiteral("text") : name;
    }

    QString number(double value){
        return QString::number(value, 'g', 10);
    }

    QString colour(const QColor& c){
        return c.name(QColor::HexArgb);
    }

    const QStringList font_extensions{
        QStringLiteral(".ttf"), QStringLiteral(".otf"), QStringLiteral(".ttc"), QStringLiteral(".otc"),
        QStringLiteral(".woff"), QStringLiteral(".woff2")
    };
}

QString text_image_path(const QString& text, const QString& style_key){
    QCryptographicHash hash(QCryptographicHash::Sha1);
    hash.addData(text.toUtf8());
    hash.addData(QByteArrayView("\x1f", 1));
    hash.addData(style_key.toUtf8());

    const QString code = QString::fromLatin1(hash.result().toHex().left(8));
    return QStringLiteral("%1/%2-%3.png").arg(QString::fromLatin1(text_image_folder), name_start(text), code);
}

QString text_style_key(const text_style& style, const QString& font_identity){
    // Settings that change nothing are left out, so they don't make a new
    // file: an outline colour without an outline, say.
    QStringList key{
        QStringLiteral("v1"),       // bump when drawing changes, so old images are redrawn
        style.family, font_identity,
        number(style.size), colour(style.color),
        style.bold ? QStringLiteral("bold") : QString(),
        style.italic ? QStringLiteral("italic") : QString(),
        number(style.letter_spacing),
        QString::number(int(style.align)),
    };

    if(style.outline > 0.0){
        key << QStringLiteral("outline") << number(style.outline) << colour(style.outline_color);
    }

    if(!style.shadow.isNull()){
        key << QStringLiteral("shadow") << number(style.shadow.x()) << number(style.shadow.y())
            << colour(style.shadow_color);
    }

    return key.join('|');
}

bool write_text_image(const QString& generated_folder, const QString& path, const QImage& image, QString* error){
    const QString file = QDir(generated_folder).filePath(path);

    auto fail = [&](const QString& why){
        if(error){
            *error = QStringLiteral("Couldn't save the text image %1: %2").arg(QDir::toNativeSeparators(file), why);
        }
        return false;
    };

    if(!QDir().mkpath(QFileInfo(file).absolutePath())){
        return fail(QStringLiteral("can't make its folder"));
    }

    // All or nothing: a half-written file would pass for the real one next run.
    QSaveFile out(file);

    if(!out.open(QIODevice::WriteOnly) || !image.save(&out, "PNG") || !out.commit()){
        return fail(out.errorString());
    }

    return true;
}

void remove_unused_text_images(const QString& generated_folder, const scene& sc){
    if(generated_folder.isEmpty()){
        return;
    }

    QSet<QString> used;

    for(const sprite& s : sc.sprites){
        used.insert(s.path);
    }

    const QDir folder(QDir(generated_folder).filePath(QString::fromLatin1(text_image_folder)));

    for(const QString& name : folder.entryList({QStringLiteral("*.png")}, QDir::Files)){
        const QString path = QStringLiteral("%1/%2").arg(QString::fromLatin1(text_image_folder), name);

        if(!used.contains(path)){
            QFile::remove(folder.filePath(name));
        }
    }
}

std::optional<loaded_font> load_font_file(const QString& file, QString* error){
    const QFileInfo info(file);
    const QString path = info.absoluteFilePath();
    const QString stamp = QStringLiteral("%1|%2").arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());

    // Qt keeps loaded fonts until the app quits: each file is loaded once,
    // and again only when it changes (the old version is dropped, or the
    // two would share a family name).
    struct known_font{
        QString stamp;
        int id{-1};
        loaded_font font;
    };

    static QHash<QString, known_font> fonts;

    if(const auto known = fonts.constFind(path); known != fonts.cend()){
        if(known->stamp == stamp){
            return known->font;
        }

        QFontDatabase::removeApplicationFont(known->id);
        fonts.remove(path);
    }

    auto fail = [error](const QString& why) -> std::optional<loaded_font> {
        if(error){
            *error = why;
        }
        return std::nullopt;
    };

    QFile in(path);

    if(!in.open(QIODevice::ReadOnly)){
        return fail(QStringLiteral("can't be read: %1").arg(in.errorString()));
    }

    const QByteArray data = in.readAll();
    const int id = QFontDatabase::addApplicationFontFromData(data);
    const QStringList families = id < 0 ? QStringList() : QFontDatabase::applicationFontFamilies(id);

    if(families.isEmpty()){
        if(id >= 0){
            QFontDatabase::removeApplicationFont(id);
        }
        return fail(QStringLiteral("isn't a font cosby can read (use a .ttf or .otf file)"));
    }

    // By its contents, not its path: the same font gives the same image
    // names on any computer.
    const QString identity = QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex());
    const loaded_font font{families.first(), identity};

    fonts.insert(path, known_font{stamp, id, font});
    return font;
}

bool is_font_file_name(const QString& font){
    if(font.contains('/') || font.contains('\\')){
        return true;
    }

    return std::any_of(font_extensions.begin(), font_extensions.end(), [&font](const QString& ext){
        return font.endsWith(ext, Qt::CaseInsensitive);
    });
}

QStringList font_files(const QStringList& folders){
    QStringList patterns;

    for(const QString& ext : font_extensions){
        patterns << '*' + ext;
    }

    QStringList files;

    for(const QString& folder : folders){
        QDirIterator it(folder, patterns, QDir::Files, QDirIterator::Subdirectories);

        while(it.hasNext()){
            files << QDir(folder).relativeFilePath(it.next());
        }
    }

    files.sort();
    return files;
}
