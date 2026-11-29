#include "ui/script_editor.h"

namespace {
    const QString first_file = QStringLiteral("main.js");
}

ScriptEditor::ScriptEditor(QWidget* parent) : QWidget(parent){
    // The widget gets it from replay_documents(), once it exists.
    m_documents.insert(first_file, document{});
    m_current = first_file;
}

QStringList ScriptEditor::files() const{
    return m_documents.keys();
}

bool ScriptEditor::has_file(const QString& file) const{
    return m_documents.contains(file);
}

QString ScriptEditor::current_file() const{
    return m_current;
}

QString ScriptEditor::text() const{
    return text(m_current);
}

QString ScriptEditor::text(const QString& file) const{
    return m_documents.value(file).text;
}

QString ScriptEditor::saved_text() const{
    return saved_text(m_current);
}

QString ScriptEditor::saved_text(const QString& file) const{
    return m_documents.value(file).saved_text;
}

bool ScriptEditor::is_modified() const{
    return is_modified(m_current);
}

bool ScriptEditor::is_modified(const QString& file) const{
    return m_documents.value(file).modified;
}

QStringList ScriptEditor::modified_files() const{
    QStringList modified;

    for(auto it = m_documents.cbegin(); it != m_documents.cend(); ++it){
        if(it->modified){
            modified.append(it.key());
        }
    }

    return modified;
}

void ScriptEditor::set_files(const QMap<QString, QString>& texts, const QString& current){
    const QMap<QString, QString> files = texts.isEmpty() ? QMap<QString, QString>{{first_file, QString()}} : texts;

    QStringList stale;

    for(const QString& file : m_documents.keys()){
        if(!files.contains(file)){
            stale.append(file);
        }
    }

    m_errors.clear();

    for(auto it = files.cbegin(); it != files.cend(); ++it){
        load(it.key(), it.value(), it.value());
    }

    // Shown before the old files go, so the widget never loses the one it shows.
    const QString shown = files.contains(current) ? current : files.firstKey();
    const bool current_changed = shown != m_current;

    m_current = shown;
    document_shown(m_current);
    apply_errors({});

    for(const QString& file : stale){
        const bool was_modified = m_documents.value(file).modified;

        m_documents.remove(file);
        document_removed(file);

        if(was_modified){
            emit modified_changed(file, false);
        }
    }

    emit files_changed();

    if(current_changed){
        emit current_file_changed(m_current);
    }
}

void ScriptEditor::set_text(const QString& text){
    load(m_current, text, text);
}

void ScriptEditor::add_file(const QString& file, const QString& text){
    const bool is_new = !m_documents.contains(file);

    load(file, text, text);

    if(is_new){
        emit files_changed();
    }
}

void ScriptEditor::reload_file(const QString& file, const QString& text){
    if(!m_documents.contains(file)){
        add_file(file, text);
        return;
    }

    load(file, text, text, true);
}

void ScriptEditor::show_file(const QString& file){
    if(file == m_current || !m_documents.contains(file)){
        return;
    }

    m_current = file;
    document_shown(file);
    apply_errors(errors_in(file));

    emit current_file_changed(file);
}

bool ScriptEditor::rename_file(const QString& from, const QString& to){
    if(from == to || !m_documents.contains(from) || m_documents.contains(to) || to.isEmpty()){
        return false;
    }

    m_documents.insert(to, m_documents.take(from));

    for(ScriptError& error : m_errors){
        if(error.file == from){
            error.file = to;
        }
    }

    document_renamed(from, to);

    if(m_current == from){
        m_current = to;
    }

    emit files_changed();

    if(m_current == to){
        emit current_file_changed(to);
    }

    return true;
}

bool ScriptEditor::remove_file(const QString& file){
    if(!m_documents.contains(file) || m_documents.size() == 1){
        return false;
    }

    const bool was_modified = m_documents.value(file).modified;

    if(m_current == file){
        // Show another file before the widget lets go of this one.
        show_file(m_documents.firstKey() != file ? m_documents.firstKey() : m_documents.lastKey());
    }

    m_documents.remove(file);
    m_errors.removeIf([&](const ScriptError& error){ return error.file == file; });

    document_removed(file);
    emit files_changed();

    if(was_modified){
        emit modified_changed(file, false);
    }

    return true;
}

void ScriptEditor::mark_saved(const QString& file, const QString& text){
    auto it = m_documents.find(file);

    if(it == m_documents.end()){
        return;
    }

    it->saved_text = text;
    update_modified(file);
}

void ScriptEditor::mark_saved(const QString& text){
    mark_saved(m_current, text);
}

void ScriptEditor::restore_state(const ScriptEditor& other){
    QMap<QString, QString> saved;

    for(const QString& file : other.files()){
        saved.insert(file, other.saved_text(file));
    }

    set_files(saved, other.current_file());

    // Unsaved text goes in as a load too: the fallback widget has no undo
    // history to keep, and the file stays modified against its saved text.
    for(const QString& file : other.modified_files()){
        load(file, other.text(file), other.saved_text(file));
    }

    show_errors(other.errors());
}

void ScriptEditor::sync(std::function<void()> done){
    if(done){
        done();
    }
}

void ScriptEditor::show_errors(const QList<ScriptError>& errors){
    m_errors = errors;
    apply_errors(errors_in(m_current));
}

QList<ScriptError> ScriptEditor::errors() const{
    return m_errors;
}

void ScriptEditor::go_to(const QString& file, int line, int column){
    show_file(file);
    go_to_line(line, column);
}

void ScriptEditor::editor_text_changed(const QString& file, const QString& text){
    auto it = m_documents.find(file);

    if(it == m_documents.end()){
        return;
    }

    it->text = text;
    update_modified(file);
}

quint64 ScriptEditor::text_generation(const QString& file) const{
    return m_documents.value(file).generation;
}

QList<ScriptError> ScriptEditor::errors_in(const QString& file) const{
    QList<ScriptError> errors;

    for(const ScriptError& error : m_errors){
        if(error.file == file || (error.file.isEmpty() && file == m_current)){
            errors.append(error);
        }
    }

    return errors;
}

void ScriptEditor::replay_documents(){
    for(auto it = m_documents.cbegin(); it != m_documents.cend(); ++it){
        document_loaded(it.key(), it->text, false);
    }

    document_shown(m_current);
    apply_errors(errors_in(m_current));
}

void ScriptEditor::load(const QString& file, const QString& text, const QString& saved_text, bool keep_view){
    document& doc = m_documents[file];

    doc.generation = ++m_generation;
    doc.text = text;
    doc.saved_text = saved_text;

    document_loaded(file, text, keep_view);

    // document_loaded() may report the text back; it's already equal then.
    doc.text = text;
    update_modified(file);
}

void ScriptEditor::update_modified(const QString& file){
    auto it = m_documents.find(file);

    if(it == m_documents.end()){
        return;
    }

    const bool modified = it->text != it->saved_text;

    if(modified == it->modified){
        return;
    }

    it->modified = modified;
    emit modified_changed(file, modified);
}
