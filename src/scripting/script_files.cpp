#include "scripting/script_files.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QTextStream>

#include <algorithm>

bool is_script_file(const QString& name){
    return name.endsWith(QStringLiteral(".js"), Qt::CaseInsensitive)
        || name.endsWith(QStringLiteral(".mjs"), Qt::CaseInsensitive);
}

std::optional<QString> read_script_text(const QString& path){
    QFile file(path);

    if(!file.open(QIODevice::ReadOnly | QIODevice::Text)){
        return std::nullopt;
    }

    return QTextStream(&file).readAll();
}

QStringList list_script_files(const QString& folder){
    QStringList files;

    if(folder.isEmpty()){
        return files;
    }

    const QDir root(folder);

    // Without QDir::Hidden, hidden files and folders are skipped.
    QDirIterator it(folder, QDir::Files, QDirIterator::Subdirectories);

    while(it.hasNext()){
        const QString path = it.next();

        if(is_script_file(path)){
            files.append(root.relativeFilePath(path));
        }
    }

    sort_script_files(files);

    return files;
}

void sort_script_files(QStringList& files){
    std::sort(files.begin(), files.end(), [](const QString& a, const QString& b){
        const int order = a.compare(b, Qt::CaseInsensitive);
        return order != 0 ? order < 0 : a < b;
    });
}

QString script_file_name(const QString& input, const QStringList& existing, QString* error){
    const auto fail = [error](const QString& message){
        if(error){
            *error = message;
        }

        return QString();
    };

    QString name = input.trimmed();
    name.replace('\\', '/');

    if(name.isEmpty()){
        return fail(QStringLiteral("Type a name for the file"));
    }

    if(name.startsWith('/') || QDir::isAbsolutePath(name)){
        return fail(QStringLiteral("Use a name inside the scripts folder, like \"fx/stars.js\""));
    }

    name = QDir::cleanPath(name);

    if(name == QStringLiteral("..") || name.startsWith(QStringLiteral("../"))){
        return fail(QStringLiteral("Use a name inside the scripts folder, like \"fx/stars.js\""));
    }

    static const QString not_allowed = QStringLiteral("<>:\"|?*");

    for(const QString& part : name.split('/')){
        if(part.startsWith('.')){
            return fail(QStringLiteral("Names can't start with a dot (\"%1\")").arg(part));
        }

        for(const QChar c : part){
            if(c.unicode() < 32 || not_allowed.contains(c)){
                return fail(QStringLiteral("Names can't contain %1").arg(
                        c.unicode() < 32 ? QStringLiteral("control characters") : QStringLiteral("\"%1\"").arg(c)));
            }
        }

        if(part.endsWith(' ')){
            return fail(QStringLiteral("Names can't end with a space (\"%1\")").arg(part));
        }
    }

    if(!is_script_file(name)){
        name += QStringLiteral(".js");
    }

    for(const QString& file : existing){
        if(file.compare(name, Qt::CaseInsensitive) == 0){
            return fail(QStringLiteral("%1 already exists").arg(file));
        }
    }

    return name;
}
