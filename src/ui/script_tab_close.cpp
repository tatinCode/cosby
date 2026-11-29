#include "ui/script_tab_close.h"
#include "ui/script_editor.h"
#include "ui/script_title_bar.h"

void discard_script_changes(ScriptEditor& editor, ScriptTitleBar& tabs, const QStringList& files,
                            const std::function<std::optional<QString>(const QString& file)>& disk_text){
    for(const QString& file : files){
        if(const std::optional<QString> text = disk_text(file)){
            editor.add_file(file, *text);
        }
        else if(file == tabs.start_file()){
            editor.add_file(file, editor.saved_text(file));
        }
        else{
            if(file == editor.current_file()){
                editor.show_file(tabs.tab_after_closing({file}));
            }

            editor.remove_file(file);
        }
    }
}

bool close_script_tabs(ScriptEditor& editor, ScriptTitleBar& tabs, const QStringList& files,
                       const script_tab_close_hooks& hooks){
    const QStringList open = tabs.open_files();
    QStringList closing;

    for(const QString& file : files){
        if(open.contains(file) && !closing.contains(file)){
            closing.append(file);
        }
    }

    // One tab stays.
    if(closing.size() >= open.size()){
        closing.removeAll(tabs.current());
    }

    if(closing.isEmpty()){
        return false;
    }

    QStringList modified;

    for(const QString& file : closing){
        if(editor.is_modified(file)){
            modified.append(file);
        }
    }

    const QMessageBox::StandardButton answer = modified.isEmpty() ? QMessageBox::Discard : hooks.ask(modified);

    if(answer != QMessageBox::Save && answer != QMessageBox::Discard){
        return false;
    }

    if(answer == QMessageBox::Save && !hooks.save(modified)){
        return false;
    }

    // Away from the closing tabs before a discarded file may go: the editor
    // would show any file in its place, not the next tab.
    if(closing.contains(editor.current_file())){
        const QString next = tabs.tab_after_closing(closing);
        editor.show_file(next);
        tabs.set_current(next);
    }

    if(answer == QMessageBox::Discard){
        discard_script_changes(editor, tabs, modified, hooks.disk_text);
    }

    tabs.close_tabs(closing);
    return true;
}
