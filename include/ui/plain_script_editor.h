#pragma once

#include "ui/script_editor.h"

#include <QHash>

class QPlainTextEdit;
class QTextDocument;

// Lightweight fallback editor. Always available; used when Monaco is
// disabled at build time, missing at run time, or fails to start.
// Each file is its own QTextDocument, with its own undo history.
class PlainScriptEditor : public ScriptEditor {
    Q_OBJECT

    public:
        explicit PlainScriptEditor(QWidget* parent = nullptr);

        void go_to_line(int line, int column = 1) override;
        QString backend_name() const override;

        QPlainTextEdit* text_edit() const;

    protected:
        void document_loaded(const QString& file, const QString& text, bool keep_view) override;
        void document_shown(const QString& file) override;
        void document_renamed(const QString& from, const QString& to) override;
        void document_removed(const QString& file) override;
        void apply_errors(const QList<ScriptError>& errors) override;

    private:
        struct page {
            QTextDocument* document = nullptr;
            int cursor = 0;     // where the cursor and scroll bar were when another file was shown
            int scroll = 0;
        };

        QPlainTextEdit* m_edit = nullptr;
        QHash<QString, page> m_pages;
        QString m_shown;
        bool m_loading = false;
};
