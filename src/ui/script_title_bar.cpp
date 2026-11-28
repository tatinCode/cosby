#include "ui/script_title_bar.h"

#include <QActionGroup>
#include <QDockWidget>
#include <QHBoxLayout>
#include <QMenu>
#include <QStyle>
#include <QToolButton>

namespace {
    QToolButton* title_button(QWidget* parent, const QString& tip){
        auto* button = new QToolButton(parent);
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolTip(tip);
        return button;
    }
}

ScriptTitleBar::ScriptTitleBar(QDockWidget* dock) :
    QWidget(dock),
    m_dock(dock)
{
    m_file = title_button(this, QString());
    m_file_menu = new QMenu(m_file);
    m_file->setMenu(m_file_menu);
    m_file->setPopupMode(QToolButton::InstantPopup);
    m_file->setToolButtonStyle(Qt::ToolButtonTextOnly);

    m_new = title_button(this, tr("New script file (Ctrl+Alt+N)"));
    m_new->setText(QStringLiteral("+"));
    connect(m_new, &QToolButton::clicked, this, &ScriptTitleBar::new_requested);

    auto* more_menu = new QMenu(this);
    m_rename = more_menu->addAction(tr("Rename..."));
    m_delete = more_menu->addAction(tr("Delete..."));
    more_menu->setToolTipsVisible(true);
    connect(m_rename, &QAction::triggered, this, [this]{ emit rename_requested(m_current); });
    connect(m_delete, &QAction::triggered, this, [this]{ emit delete_requested(m_current); });

    m_more = title_button(this, tr("Rename or delete this file"));
    m_more->setText(QStringLiteral("⋯"));
    m_more->setMenu(more_menu);
    m_more->setPopupMode(QToolButton::InstantPopup);
    m_more->setStyleSheet(QStringLiteral("QToolButton::menu-indicator { image: none; }"));

    // A title bar of our own means no buttons from Qt.
    m_float = title_button(this, QString());
    m_float->setIcon(style()->standardIcon(QStyle::SP_TitleBarNormalButton));
    connect(m_float, &QToolButton::clicked, dock, [dock]{ dock->setFloating(!dock->isFloating()); });

    m_close = title_button(this, tr("Close the script editor (Alt+1 brings it back)"));
    m_close->setIcon(style()->standardIcon(QStyle::SP_TitleBarCloseButton));
    connect(m_close, &QToolButton::clicked, dock, &QDockWidget::close);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(4, 1, 2, 1);
    layout->setSpacing(2);
    layout->addWidget(m_file);
    layout->addWidget(m_new);
    layout->addWidget(m_more);
    layout->addStretch();
    layout->addWidget(m_float);
    layout->addWidget(m_close);

    connect(dock, &QDockWidget::featuresChanged, this, &ScriptTitleBar::update_buttons);
    connect(dock, &QDockWidget::topLevelChanged, this, &ScriptTitleBar::update_buttons);

    update_files();
    update_buttons();
}

void ScriptTitleBar::set_files(const QStringList& files, const QString& start_file){
    m_files = files;
    m_start = start_file;
    update_files();
}

void ScriptTitleBar::set_current(const QString& file){
    m_current = file;
    update_files();
}

void ScriptTitleBar::set_modified(const QStringList& modified){
    if(modified == m_modified){
        return;
    }

    m_modified = modified;
    update_files();
}

void ScriptTitleBar::set_editable(bool editable){
    m_editable = editable;
    update_files();
}

QString ScriptTitleBar::current() const{
    return m_current;
}

QToolButton* ScriptTitleBar::file_button() const{
    return m_file;
}

QToolButton* ScriptTitleBar::more_button() const{
    return m_more;
}

void ScriptTitleBar::update_files(){
    m_file_menu->clear();

    auto* group = new QActionGroup(m_file_menu);

    for(const QString& file : m_files){
        QAction* action = m_file_menu->addAction(label(file));
        action->setCheckable(true);
        action->setChecked(file == m_current);
        action->setActionGroup(group);
        connect(action, &QAction::triggered, this, [this, file]{ emit file_activated(file); });
    }

    m_file->setText(label(m_current));
    m_file->setEnabled(!m_files.isEmpty());

    QStringList tip{tr("%1: click to show another file").arg(m_current)};

    if(m_current == m_start){
        tip << tr("The start file: Run Script (F5) runs this one, and it imports the others");
    }

    if(m_modified.contains(m_current)){
        tip << tr("Unsaved changes");
    }

    m_file->setToolTip(tip.join('\n'));

    m_new->setEnabled(m_editable);

    // The start file stays where project.cosby says it is.
    const bool can_change = m_editable && !m_current.isEmpty() && m_current != m_start;
    const QString start_tip = m_current == m_start ? tr("The start file can't be renamed or deleted") : QString();

    m_rename->setEnabled(can_change);
    m_delete->setEnabled(can_change);
    m_rename->setToolTip(start_tip);
    m_delete->setToolTip(start_tip);
}

void ScriptTitleBar::update_buttons(){
    const QDockWidget::DockWidgetFeatures features = m_dock->features();

    m_float->setVisible(features.testFlag(QDockWidget::DockWidgetFloatable));
    m_close->setVisible(features.testFlag(QDockWidget::DockWidgetClosable));
    m_float->setToolTip(m_dock->isFloating() ? tr("Put the script editor back in the window")
                                             : tr("Float the script editor in its own window"));
}

QString ScriptTitleBar::label(const QString& file) const{
    QString text = file;

    if(file == m_start){
        text.prepend(QStringLiteral("▶ "));
    }

    if(m_modified.contains(file)){
        text.append(QStringLiteral(" ●"));
    }

    return text;
}
