#include "ui/script_disk_sync.h"
#include "ui/script_editor.h"
#include "ui/script_title_bar.h"
#include "scripting/script_files.h"

#include <QDir>

bool ScriptDiskSync::changes::any() const{
    return !added.isEmpty() || !removed.isEmpty() || !reloaded.isEmpty();
}

ScriptDiskSync::changes ScriptDiskSync::update(ScriptEditor& editor, ScriptTitleBar& tabs,
                                               const QString& folder, const QString& start_file){
    changes result;

    if(folder.isEmpty()){
        return result;
    }

    const QStringList on_disk = list_script_files(folder);

    for(const QString& file : on_disk){
        const std::optional<QString> text = read_script_text(QDir(folder).filePath(file));

        if(!text){
            continue;
        }

        if(!editor.has_file(file)){
            editor.add_file(file, *text);
            result.added.append(file);
        }
        else if(*text == editor.saved_text(file)){
            m_reported.remove(file);
        }
        else if(*text == editor.text(file)){
            // Saved elsewhere with the same text: nothing's unsaved any more.
            editor.mark_saved(file, *text);
            m_reported.remove(file);
        }
        else if(!editor.is_modified(file)){
            editor.reload_file(file, *text);
            m_reported.remove(file);
            result.reloaded.append(file);
        }
        else if(!m_reported.contains(file) || m_reported.value(file) != *text){
            m_reported.insert(file, *text);
            result.conflicts.append(file);
        }
    }

    for(const QString& file : editor.files()){
        if(file == start_file || on_disk.contains(file) || editor.is_modified(file)){
            continue;
        }

        // The next tab, not whichever file the editor would pick.
        if(file == editor.current_file()){
            editor.show_file(tabs.tab_after_closing({file}));
        }

        if(editor.remove_file(file)){
            m_reported.remove(file);
            result.removed.append(file);
        }
    }

    return result;
}

QStringList ScriptDiskSync::changed_on_disk(const ScriptEditor& editor, const QString& folder, const QStringList& files){
    QStringList changed;

    if(folder.isEmpty()){
        return changed;
    }

    for(const QString& file : files){
        const std::optional<QString> text = read_script_text(QDir(folder).filePath(file));

        // Not on disk (deleted there): saving only puts it back.
        if(text && *text != editor.saved_text(file)){
            changed.append(file);
        }
    }

    return changed;
}

void ScriptDiskSync::clear(){
    m_reported.clear();
}
