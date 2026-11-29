#pragma once

#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <functional>

// A mark on a script line: an error that stopped the run, or a warning
// (the run worked, but e.g. an image it uses wasn't found).
struct ScriptError {
    int line = 0;       // 1-based
    int column = 0;     // 1-based, 0 marks the whole line
    QString message;
    bool warning = false;
    QString file;       // the file it's in; empty means the current file
};

// The script editor as MainWindow sees it. Implementations: PlainScriptEditor
// (QPlainTextEdit) and MonacoEditor (QWebEngineView, optional at build time).
//
// It holds several files ("main.js", "fx/stars.js"), each with its own text,
// undo history and saved text, and shows one of them: the current file.
// There's always at least one; a new editor has an empty "main.js".
//
// The base class owns the text/saved-text bookkeeping, so "modified" means
// exactly "differs from what was last loaded or saved", including after undo.
class ScriptEditor : public QWidget {
    Q_OBJECT

    public:
        explicit ScriptEditor(QWidget* parent = nullptr);

        // Sorted by path, case-sensitively; lists shown to the user use
        // sort_script_files().
        QStringList files() const;
        bool has_file(const QString& file) const;
        QString current_file() const;

        // Latest text known to C++. Call sync() first when it must include
        // the very last keystroke (asynchronous editors lag slightly behind).
        // Without a file: the current one.
        QString text() const;
        QString text(const QString& file) const;
        QString saved_text() const;
        QString saved_text(const QString& file) const;
        bool is_modified() const;
        bool is_modified(const QString& file) const;
        QStringList modified_files() const;

        // Replaces all files with `texts` (unmodified, no undo history) and
        // shows `current` (the first file when it isn't one of them).
        // Without texts: one empty "main.js".
        void set_files(const QMap<QString, QString>& texts, const QString& current);

        // Replaces the current file's text, clears its undo history and
        // marks it as unmodified.
        void set_text(const QString& text);

        // Adds a file with `text`, unmodified, without showing it. An
        // existing file gets the text, as set_text() would.
        void add_file(const QString& file, const QString& text);
        // A file's new text from disk: like add_file(), but the cursor and
        // scroll position stay where they were, as near as the text allows.
        void reload_file(const QString& file, const QString& text);
        void show_file(const QString& file);

        // Keeps text, saved text and the marks; false when `from` isn't a
        // file or `to` already is.
        bool rename_file(const QString& from, const QString& to);

        // False for the only file. Shows the first other file when `file`
        // was the current one.
        bool remove_file(const QString& file);

        // Records that `text` was written to disk.
        void mark_saved(const QString& file, const QString& text);
        void mark_saved(const QString& text);   // the current file

        // Takes over the files of another editor (used when falling back);
        // undo histories don't come along.
        void restore_state(const ScriptEditor& other);

        // Calls `done` once text() is current. May be called synchronously.
        virtual void sync(std::function<void()> done);

        // Highlights errors (red) and warnings (yellow) in their files; an
        // empty list clears them.
        void show_errors(const QList<ScriptError>& errors);
        QList<ScriptError> errors() const;

        // Shows `file` (when it's one) and puts the cursor on the line.
        void go_to(const QString& file, int line, int column = 1);
        virtual void go_to_line(int line, int column = 1) = 0;

        // Short name for status messages, e.g. "Monaco".
        virtual QString backend_name() const = 0;

    signals:
        // A file's text became different from its saved text, or the same again.
        void modified_changed(const QString& file, bool modified);
        // Files were added, removed or renamed.
        void files_changed();
        void current_file_changed(const QString& file);

        void save_requested();
        void run_requested();

        // The editor cannot work any more; MainWindow replaces it.
        void failed(const QString& reason);

    protected:
        // The widget's side of the files. document_loaded() creates a file's
        // document, or replaces its text and resets its undo history; the
        // cursor goes to the start unless `keep_view`.
        virtual void document_loaded(const QString& file, const QString& text, bool keep_view) = 0;
        virtual void document_shown(const QString& file) = 0;
        virtual void document_renamed(const QString& from, const QString& to) = 0;
        virtual void document_removed(const QString& file) = 0;

        // The marks of the current file.
        virtual void apply_errors(const QList<ScriptError>& errors) = 0;

        // Subclasses call this whenever the user changes a file's text.
        void editor_text_changed(const QString& file, const QString& text);

        // Bumped whenever a file's text is loaded; async results carrying
        // an older generation are stale and must be dropped. 0 for no file.
        quint64 text_generation(const QString& file) const;

        // The marks for `file` (errors without a file belong to the current one).
        QList<ScriptError> errors_in(const QString& file) const;

        // Hands every file to the widget again: document_loaded() for each,
        // document_shown() and apply_errors() for the current one. Called
        // once the widget can take them (end of the constructor, or when a
        // page has loaded).
        void replay_documents();

    private:
        struct document {
            QString text;
            QString saved_text;
            bool modified = false;
            quint64 generation = 0;
        };

        void load(const QString& file, const QString& text, const QString& saved_text, bool keep_view = false);
        void update_modified(const QString& file);

        QMap<QString, document> m_documents;
        QString m_current;
        QList<ScriptError> m_errors;
        quint64 m_generation = 0;
};
