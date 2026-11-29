#include "project/session.h"

#include <QFileInfo>
#include <QSettings>
#include <QVariantMap>

namespace {
    const QString last_project_key = QStringLiteral("session/last_project");
    // project path -> {"files": [...], "current": "..."}
    const QString script_tabs_key = QStringLiteral("session/script_tabs");

    QString normalized(const QString& project_file_path){
        return project_file_path.isEmpty() ? QString() : QFileInfo(project_file_path).absoluteFilePath();
    }
}

QString take_last_project(QSettings& settings){
    const QString path = settings.value(last_project_key).toString();
    settings.remove(last_project_key);
    return path;
}

void remember_last_project(QSettings& settings, const QString& project_file_path){
    const QString path = normalized(project_file_path);

    if(path.isEmpty()){
        settings.remove(last_project_key);
    }
    else{
        settings.setValue(last_project_key, path);
    }
}

script_tabs load_script_tabs(const QSettings& settings, const QString& project_file_path){
    const QVariantMap entry = settings.value(script_tabs_key).toMap().value(normalized(project_file_path)).toMap();

    return {entry.value("files").toStringList(), entry.value("current").toString()};
}

void save_script_tabs(QSettings& settings, const QString& project_file_path,
                      const script_tabs& tabs, const QStringList& keep){
    const QString path = normalized(project_file_path);

    if(path.isEmpty()){
        return;
    }

    QVariantMap all = settings.value(script_tabs_key).toMap();
    QStringList kept;

    for(const QString& project : keep){
        kept.append(normalized(project));
    }

    for(auto it = all.begin(); it != all.end();){
        if(it.key() != path && !kept.contains(it.key())){
            it = all.erase(it);
        }
        else{
            ++it;
        }
    }

    all.insert(path, QVariantMap{{"files", tabs.files}, {"current", tabs.current}});
    settings.setValue(script_tabs_key, all);
}
