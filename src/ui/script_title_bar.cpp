#include "ui/script_title_bar.h"
#include "ui/script_file_popup.h"

#include <QAction>
#include <QDockWidget>
#include <QEvent>
#include <QHBoxLayout>
#include <QMenu>
#include <QSignalBlocker>
#include <QStyle>
#include <QTabBar>
#include <QToolButton>

namespace {
    // Qt's minimum makes room for the scroll buttons even when the tabs
    // need less, which left a gap before + with only a tab or two.
    class FileTabBar : public QTabBar {
        public:
            using QTabBar::QTabBar;

            QSize minimumSizeHint() const override{
                return QTabBar::minimumSizeHint().boundedTo(sizeHint());
            }
    };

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
    m_files_button = title_button(this, tr("All script files, in their folders"));
    m_files_button->setText(tr("Files"));
    m_files_button->setIcon(style()->standardIcon(QStyle::SP_DirIcon));
    m_files_button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);

    m_popup = new ScriptFilePopup(m_files_button);
    connect(m_files_button, &QToolButton::clicked, this, [this]{
        if(m_popup->isVisible()){
            m_popup->hide();
        }
        else{
            m_popup->popup();
        }
    });
    connect(m_popup, &ScriptFilePopup::file_activated, this, &ScriptTitleBar::file_activated);
    connect(m_popup, &ScriptFilePopup::new_requested, this, &ScriptTitleBar::new_requested);
    connect(m_popup, &ScriptFilePopup::rename_requested, this, &ScriptTitleBar::rename_requested);
    connect(m_popup, &ScriptFilePopup::delete_requested, this, &ScriptTitleBar::delete_requested);

    m_tabs = new FileTabBar(this);
    m_tabs->setDocumentMode(true);
    m_tabs->setDrawBase(false);
    m_tabs->setExpanding(false);
    m_tabs->setMovable(true);
    m_tabs->setUsesScrollButtons(true);
    m_tabs->setElideMode(Qt::ElideNone);
    m_tabs->setFocusPolicy(Qt::NoFocus);
    m_tabs->setContextMenuPolicy(Qt::CustomContextMenu);
    // Never wider than its tabs, so + comes right after the last one.
    m_tabs->setSizePolicy(QSizePolicy::Maximum, m_tabs->sizePolicy().verticalPolicy());

    // Changes made here block the tab bar's signals: these are the user's.
    connect(m_tabs, &QTabBar::currentChanged, this, [this](int index){
        if(index >= 0){
            emit file_activated(tab_file(index));
        }
    });
    connect(m_tabs, &QTabBar::tabCloseRequested, this, [this](int index){
        emit close_requested({tab_file(index)});
    });
    connect(m_tabs, &QTabBar::tabMoved, this, &ScriptTitleBar::open_files_changed);
    connect(m_tabs, &QTabBar::customContextMenuRequested, this, [this](const QPoint& pos){
        const int index = m_tabs->tabAt(pos);

        if(index >= 0){
            QMenu menu(this);
            fill_tab_menu(&menu, index);
            menu.exec(m_tabs->mapToGlobal(pos));
        }
    });

    m_new = title_button(this, tr("New script file (Ctrl+Alt+N)"));
    m_new->setText(QStringLiteral("+"));
    connect(m_new, &QToolButton::clicked, this, [this]{ emit new_requested(QString()); });

    // A title bar of our own means no buttons from Qt. No close button:
    // Alt+1 and the View menu hide the editor.
    m_float = title_button(this, QString());
    connect(m_float, &QToolButton::clicked, dock, [this, dock]{
        // Docked at the screen's size otherwise.
        leave_full_screen();
        dock->setFloating(!dock->isFloating());
    });

    m_full_screen = title_button(this, QString());
    connect(m_full_screen, &QToolButton::clicked, this, &ScriptTitleBar::toggle_full_screen);

    // F11 anywhere in the panel, the editor included.
    auto* full_screen_key = new QAction(dock);
    full_screen_key->setShortcut(QKeySequence(Qt::Key_F11));
    full_screen_key->setShortcutContext(Qt::WidgetWithChildrenShortcut);
    dock->addAction(full_screen_key);
    connect(full_screen_key, &QAction::triggered, this, &ScriptTitleBar::toggle_full_screen);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(2, 1, 2, 1);
    layout->setSpacing(0);
    layout->addWidget(m_files_button);
    layout->addSpacing(2);
    layout->addWidget(m_tabs);
    layout->addWidget(m_new);
    layout->addStretch();
    layout->addWidget(m_full_screen);
    layout->addSpacing(2);
    layout->addWidget(m_float);

    connect(dock, &QDockWidget::featuresChanged, this, &ScriptTitleBar::update_buttons);
    connect(dock, &QDockWidget::topLevelChanged, this, [this](bool floating){
        // Docked by a double-click on the title bar, say.
        if(!floating){
            leave_full_screen();
        }

        update_buttons();
    });
    // Full screen on and off, also by the window manager.
    dock->installEventFilter(this);

    update_tabs();
    update_buttons();
}

void ScriptTitleBar::set_files(const QStringList& files, const QString& start_file){
    m_files = files;
    m_start = start_file;

    bool closed = false;

    {
        const QSignalBlocker block(m_tabs);

        for(int i = m_tabs->count() - 1; i >= 0; --i){
            if(!files.contains(tab_file(i))){
                m_tabs->removeTab(i);
                closed = true;
            }
        }
    }

    m_popup->set_files(files, start_file);
    update_tabs();

    if(closed){
        emit open_files_changed();
    }
}

void ScriptTitleBar::set_current(const QString& file){
    const int shown = tab_index(file);

    if(file.isEmpty() || (file == m_current && shown >= 0 && m_tabs->currentIndex() == shown)){
        return;
    }

    m_current = file;

    {
        const QSignalBlocker block(m_tabs);
        int index = tab_index(file);

        if(index < 0){
            index = m_tabs->insertTab(m_tabs->currentIndex() + 1, QString());
            m_tabs->setTabData(index, file);
        }

        m_tabs->setCurrentIndex(index);
    }

    update_tabs();
    emit open_files_changed();
}

void ScriptTitleBar::set_modified(const QStringList& modified){
    if(modified == m_modified){
        return;
    }

    m_modified = modified;
    update_tabs();
}

void ScriptTitleBar::set_editable(bool editable){
    m_editable = editable;
    m_new->setEnabled(editable);
    m_popup->set_editable(editable);
}

QString ScriptTitleBar::current() const{
    return m_current;
}

QString ScriptTitleBar::start_file() const{
    return m_start;
}

QStringList ScriptTitleBar::open_files() const{
    QStringList files;

    for(int i = 0; i < m_tabs->count(); ++i){
        files.append(tab_file(i));
    }

    return files;
}

void ScriptTitleBar::set_open_files(const QStringList& files){
    QStringList wanted;

    for(const QString& file : files){
        if(m_files.contains(file) && !wanted.contains(file)){
            wanted.append(file);
        }
    }

    if(!m_current.isEmpty() && !wanted.contains(m_current)){
        wanted.append(m_current);
    }

    {
        const QSignalBlocker block(m_tabs);

        while(m_tabs->count() > 0){
            m_tabs->removeTab(0);
        }

        for(const QString& file : wanted){
            m_tabs->setTabData(m_tabs->addTab(QString()), file);
        }

        m_tabs->setCurrentIndex(tab_index(m_current));
    }

    update_tabs();
    emit open_files_changed();
}

void ScriptTitleBar::rename_tab(const QString& from, const QString& to){
    const int index = tab_index(from);

    if(index >= 0){
        m_tabs->setTabData(index, to);
    }

    if(m_current == from){
        m_current = to;
    }

    update_tabs();
    emit open_files_changed();
}

QString ScriptTitleBar::tab_after_closing(const QStringList& files) const{
    if(!files.contains(m_current)){
        return m_current;
    }

    const int current = tab_index(m_current);

    for(int i = current + 1; i < m_tabs->count(); ++i){
        if(!files.contains(tab_file(i))){
            return tab_file(i);
        }
    }

    for(int i = current - 1; i >= 0; --i){
        if(!files.contains(tab_file(i))){
            return tab_file(i);
        }
    }

    return m_current;
}

void ScriptTitleBar::close_tabs(const QStringList& files){
    bool closed = false;

    {
        const QSignalBlocker block(m_tabs);

        for(const QString& file : files){
            const int index = tab_index(file);

            if(file != m_current && index >= 0 && m_tabs->count() > 1){
                m_tabs->removeTab(index);
                closed = true;
            }
        }

        m_tabs->setCurrentIndex(tab_index(m_current));
    }

    update_tabs();

    if(closed){
        emit open_files_changed();
    }
}

QString ScriptTitleBar::neighbour(int step) const{
    const int count = m_tabs->count();
    const int current = tab_index(m_current);

    if(count == 0 || current < 0){
        return m_current;
    }

    return tab_file(((current + step) % count + count) % count);
}

void ScriptTitleBar::toggle_full_screen(){
    if(!m_dock->isFloating()){
        return;
    }

    if(m_dock->isFullScreen()){
        leave_full_screen();
    }
    else{
        m_dock->showFullScreen();
    }
}

void ScriptTitleBar::leave_full_screen(){
    if(!m_dock->isFullScreen()){
        return;
    }

    // The window manager may resize it later; the geometry is set now.
    const QRect normal = m_dock->normalGeometry();
    m_dock->showNormal();

    if(normal.isValid()){
        m_dock->setGeometry(normal);
    }
}

bool ScriptTitleBar::eventFilter(QObject* watched, QEvent* event){
    if(watched == m_dock && event->type() == QEvent::WindowStateChange){
        update_buttons();
    }

    return QWidget::eventFilter(watched, event);
}

QTabBar* ScriptTitleBar::tab_bar() const{
    return m_tabs;
}

QToolButton* ScriptTitleBar::files_button() const{
    return m_files_button;
}

QToolButton* ScriptTitleBar::float_button() const{
    return m_float;
}

QToolButton* ScriptTitleBar::new_button() const{
    return m_new;
}

QToolButton* ScriptTitleBar::full_screen_button() const{
    return m_full_screen;
}

ScriptFilePopup* ScriptTitleBar::file_popup() const{
    return m_popup;
}

void ScriptTitleBar::fill_tab_menu(QMenu* menu, int index){
    const QString file = tab_file(index);
    const bool several = m_tabs->count() > 1;

    QAction* close = menu->addAction(tr("Close"));
    close->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_W));
    close->setEnabled(several);
    connect(close, &QAction::triggered, this, [this, file]{ emit close_requested({file}); });

    QAction* others = menu->addAction(tr("Close Others"));
    others->setEnabled(several);
    connect(others, &QAction::triggered, this, [this, file]{
        QStringList files = open_files();
        files.removeAll(file);
        emit close_requested(files);
    });

    menu->addSeparator();

    const bool can_change = m_editable && file != m_start;

    QAction* rename = menu->addAction(tr("Rename..."));
    QAction* remove = menu->addAction(tr("Delete..."));
    rename->setEnabled(can_change);
    remove->setEnabled(can_change);

    if(file == m_start){
        menu->setToolTipsVisible(true);
        rename->setToolTip(tr("The start file can't be renamed or deleted"));
        remove->setToolTip(rename->toolTip());
    }

    connect(rename, &QAction::triggered, this, [this, file]{ emit rename_requested(file); });
    connect(remove, &QAction::triggered, this, [this, file]{ emit delete_requested(file); });
}

int ScriptTitleBar::tab_index(const QString& file) const{
    for(int i = 0; i < m_tabs->count(); ++i){
        if(tab_file(i) == file){
            return i;
        }
    }

    return -1;
}

QString ScriptTitleBar::tab_file(int index) const{
    return m_tabs->tabData(index).toString();
}

void ScriptTitleBar::update_tabs(){
    for(int i = 0; i < m_tabs->count(); ++i){
        const QString file = tab_file(i);
        QStringList tip{file};

        if(file == m_start){
            tip << tr("The start file: Run Script (F5) runs this one, and it imports the others");
        }

        if(m_modified.contains(file)){
            tip << tr("Unsaved changes");
        }

        m_tabs->setTabText(i, label(file));
        m_tabs->setTabToolTip(i, tip.join('\n'));
    }

    // The last tab can't be closed.
    m_tabs->setTabsClosable(m_tabs->count() > 1);

    m_popup->set_open_files(open_files());
    m_popup->set_current(m_current);
    m_popup->set_modified(m_modified);
}

void ScriptTitleBar::update_buttons(){
    const bool floating = m_dock->isFloating();

    m_float->setVisible(m_dock->features().testFlag(QDockWidget::DockWidgetFloatable));
    m_float->setIcon(style()->standardIcon(floating ? QStyle::SP_TitleBarMaxButton : QStyle::SP_TitleBarNormalButton));
    m_float->setToolTip(floating ? tr("Put the script editor back in the window")
                                 : tr("Open the script editor in its own window"));

    const bool full_screen = m_dock->isFullScreen();
    const QIcon icon = QIcon::fromTheme(full_screen ? QIcon::ThemeIcon::ViewRestore : QIcon::ThemeIcon::ViewFullscreen);

    m_full_screen->setVisible(floating);
    m_full_screen->setIcon(icon);
    // No icon in the theme: the text shows instead.
    m_full_screen->setText(icon.isNull() ? (full_screen ? tr("Exit Full Screen") : tr("Full Screen")) : QString());
    m_full_screen->setToolTip(full_screen ? tr("Exit full screen (F11)") : tr("Full screen (F11)"));
}

QString ScriptTitleBar::label(const QString& file) const{
    const QString name = file.section('/', -1);
    QString text = name;

    // Two open files called the same: say which folder each is in.
    bool same_name = false;

    for(int i = 0; i < m_tabs->count() && !same_name; ++i){
        const QString other = tab_file(i);
        same_name = other != file && other.section('/', -1) == name;
    }

    const QString folder = file.section('/', 0, -2);

    if(same_name && !folder.isEmpty()){
        text += QStringLiteral(" · ") + folder;
    }

    if(file == m_start){
        text.prepend(QStringLiteral("▶ "));
    }

    if(m_modified.contains(file)){
        text.append(QStringLiteral(" ●"));
    }

    return text;
}
