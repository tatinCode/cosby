#include "ui/plain_script_editor.h"

#include <QFontDatabase>
#include <QFontMetricsF>
#include <QPlainTextDocumentLayout>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTextBlock>
#include <QTextDocument>
#include <QVBoxLayout>

#include <algorithm>

PlainScriptEditor::PlainScriptEditor(QWidget* parent) :
    ScriptEditor(parent),
    m_edit(new QPlainTextEdit(this))
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_edit);

    setFocusProxy(m_edit);

    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    font.setPointSizeF(std::max(font.pointSizeF(), 12.0));
    m_edit->setFont(font);
    m_edit->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_edit->setTabStopDistance(4 * QFontMetricsF(m_edit->font()).horizontalAdvance(QLatin1Char(' ')));

    replay_documents();
}

void PlainScriptEditor::document_loaded(const QString& file, const QString& text, bool keep_view){
    page& p = m_pages[file];
    const bool shown = p.document && p.document == m_edit->document();
    int cursor = 0;
    int scroll = 0;

    if(keep_view){
        cursor = shown ? m_edit->textCursor().position() : p.cursor;
        scroll = shown ? m_edit->verticalScrollBar()->value() : p.scroll;
    }

    if(!p.document){
        p.document = new QTextDocument(this);
        p.document->setDocumentLayout(new QPlainTextDocumentLayout(p.document));
        p.document->setDefaultFont(m_edit->font());

        QTextDocument* document = p.document;

        connect(document, &QTextDocument::contentsChanged, this, [this, document]{
            if(m_loading){
                return;
            }

            for(auto it = m_pages.cbegin(); it != m_pages.cend(); ++it){
                if(it->document == document){
                    editor_text_changed(it.key(), document->toPlainText());
                    return;
                }
            }
        });
    }

    m_loading = true;
    p.document->setPlainText(text);     // also clears the undo history
    m_loading = false;

    p.cursor = std::clamp(cursor, 0, std::max(0, p.document->characterCount() - 1));
    p.scroll = scroll;

    if(shown && keep_view){
        QTextCursor at(p.document);
        at.setPosition(p.cursor);
        m_edit->setTextCursor(at);
        m_edit->verticalScrollBar()->setValue(p.scroll);
    }

    if(file == m_shown){
        m_edit->setExtraSelections({});
    }
}

void PlainScriptEditor::document_shown(const QString& file){
    const auto next = m_pages.constFind(file);

    if(next == m_pages.cend() || next->document == m_edit->document()){
        m_shown = file;
        return;
    }

    if(m_pages.contains(m_shown)){
        page& previous = m_pages[m_shown];
        previous.cursor = m_edit->textCursor().position();
        previous.scroll = m_edit->verticalScrollBar()->value();
    }

    m_shown = file;

    m_loading = true;
    m_edit->setExtraSelections({});
    m_edit->setDocument(next->document);
    m_loading = false;

    QTextCursor cursor(next->document);
    cursor.setPosition(qBound(0, next->cursor, next->document->characterCount() - 1));
    m_edit->setTextCursor(cursor);
    m_edit->verticalScrollBar()->setValue(next->scroll);
}

void PlainScriptEditor::document_renamed(const QString& from, const QString& to){
    m_pages.insert(to, m_pages.take(from));

    if(m_shown == from){
        m_shown = to;
    }
}

void PlainScriptEditor::document_removed(const QString& file){
    const page p = m_pages.take(file);

    // ScriptEditor shows another file first; never delete the one on screen.
    if(p.document && p.document != m_edit->document()){
        p.document->deleteLater();
    }
}

void PlainScriptEditor::apply_errors(const QList<ScriptError>& errors){
    QList<QTextEdit::ExtraSelection> selections;

    for(const ScriptError& error : errors){
        const QTextBlock block = m_edit->document()->findBlockByNumber(error.line - 1);

        if(!block.isValid()){
            continue;
        }

        QTextEdit::ExtraSelection selection;
        selection.cursor = QTextCursor(block);
        selection.format.setBackground(error.warning ? QColor(100, 80, 20) : QColor(120, 30, 30));
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.format.setToolTip(error.message);

        selections.append(selection);
    }

    m_edit->setExtraSelections(selections);
}

void PlainScriptEditor::go_to_line(int line, int column){
    const QTextBlock block = m_edit->document()->findBlockByNumber(line - 1);

    if(!block.isValid()){
        return;
    }

    QTextCursor cursor(block);
    cursor.movePosition(QTextCursor::Right, QTextCursor::MoveAnchor,
            qBound(0, column - 1, block.length() - 1));

    m_edit->setTextCursor(cursor);
    m_edit->centerCursor();
    m_edit->setFocus();
}

QString PlainScriptEditor::backend_name() const{
    return QStringLiteral("plain text");
}

QPlainTextEdit* PlainScriptEditor::text_edit() const{
    return m_edit;
}
