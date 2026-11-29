#include "ui/script_file_popup.h"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QMouseEvent>
#include <QScreen>
#include <QStyle>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <algorithm>

namespace {
    constexpr int path_role = Qt::UserRole;
    constexpr int folder_role = Qt::UserRole + 1;

    bool is_folder(const QTreeWidgetItem* item){
        return item && item->data(0, folder_role).toBool();
    }

    QString path_of(const QTreeWidgetItem* item){
        return item ? item->data(0, path_role).toString() : QString();
    }

    // Folders before files, each A-Z regardless of case, as file managers do.
    bool tree_order(const QString& a, const QString& b){
        const QStringList pa = a.split('/');
        const QStringList pb = b.split('/');
        const qsizetype common = std::min(pa.size(), pb.size());

        for(qsizetype i = 0; i < common; ++i){
            if(pa.at(i) == pb.at(i)){
                continue;
            }

            const bool a_folder = i < pa.size() - 1;
            const bool b_folder = i < pb.size() - 1;

            if(a_folder != b_folder){
                return a_folder;
            }

            const int order = pa.at(i).compare(pb.at(i), Qt::CaseInsensitive);
            return order != 0 ? order < 0 : pa.at(i) < pb.at(i);
        }

        return pa.size() < pb.size();
    }
}

ScriptFilePopup::ScriptFilePopup(QWidget* anchor) :
    QFrame(anchor, Qt::Popup),
    m_anchor(anchor)
{
    setFrameShape(QFrame::StyledPanel);

    auto* title = new QLabel(tr("Script files"), this);
    title->setEnabled(false);   // a heading, greyed like one

    m_new = new QToolButton(this);
    m_new->setText(QStringLiteral("+"));
    m_new->setAutoRaise(true);
    m_new->setToolTip(tr("New script file (Ctrl+Alt+N)"));
    connect(m_new, &QToolButton::clicked, this, [this]{
        hide();
        emit new_requested(QString());
    });

    m_tree = new QTreeWidget(this);
    m_tree->setHeaderHidden(true);
    m_tree->setColumnCount(1);
    m_tree->setIndentation(14);
    m_tree->setUniformRowHeights(true);
    m_tree->setExpandsOnDoubleClick(false);     // one click opens and shuts a folder
    m_tree->setContextMenuPolicy(Qt::CustomContextMenu);
    m_tree->setToolTip(tr("Click a file to open it in a tab. Right-click for more."));

    connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item){ on_clicked(item); });
    // Enter on a file; double clicks already came through as clicks.
    connect(m_tree, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem* item){
        if(item && !is_folder(item)){
            emit file_activated(path_of(item));
        }
    });
    connect(m_tree, &QTreeWidget::itemExpanded, this, [this](QTreeWidgetItem* item){
        m_collapsed.remove(path_of(item));
    });
    connect(m_tree, &QTreeWidget::itemCollapsed, this, [this](QTreeWidgetItem* item){
        m_collapsed.insert(path_of(item));
    });
    connect(m_tree, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint& pos){
        QMenu menu(this);
        fill_menu(&menu, m_tree->itemAt(pos));
        menu.exec(m_tree->viewport()->mapToGlobal(pos));
    });

    auto* header = new QHBoxLayout;
    header->setContentsMargins(4, 0, 0, 0);
    header->addWidget(title);
    header->addStretch();
    header->addWidget(m_new);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(4, 4, 4, 4);
    layout->setSpacing(2);
    layout->addLayout(header);
    layout->addWidget(m_tree);
}

void ScriptFilePopup::set_files(const QStringList& files, const QString& start_file){
    m_files = files;
    m_start = start_file;
    rebuild();
}

void ScriptFilePopup::set_open_files(const QStringList& files){
    m_open = files;
    update_items();
}

void ScriptFilePopup::set_current(const QString& file){
    m_current = file;
    update_items();
}

void ScriptFilePopup::set_modified(const QStringList& files){
    m_modified = files;
    update_items();
}

void ScriptFilePopup::set_editable(bool editable){
    m_editable = editable;
    m_new->setEnabled(editable);
}

void ScriptFilePopup::popup(){
    // Tall enough for the files, within reason.
    int rows = 0;

    for(QTreeWidgetItemIterator it(m_tree); *it; ++it){
        ++rows;
    }

    const int row_height = std::max(m_tree->sizeHintForRow(0), fontMetrics().height() + 4);
    const int height = std::clamp(rows * row_height + 2 * m_tree->frameWidth() + 40, 140, 440);
    const int width = std::max(280, m_anchor->width());

    QRect area(m_anchor->mapToGlobal(QPoint(0, m_anchor->height())), QSize(width, height));

    // On the screen, even with the panel at its edge.
    if(const QScreen* screen = m_anchor->screen()){
        const QRect available = screen->availableGeometry();

        if(area.right() > available.right()){
            area.moveRight(available.right());
        }

        if(area.bottom() > available.bottom()){
            area.moveBottom(m_anchor->mapToGlobal(QPoint()).y() - 1);
        }

        area.moveLeft(std::max(area.left(), available.left()));
        area.moveTop(std::max(area.top(), available.top()));
    }

    setGeometry(area);
    show();
    m_tree->setFocus();
}

QTreeWidget* ScriptFilePopup::tree() const{
    return m_tree;
}

void ScriptFilePopup::fill_menu(QMenu* menu, QTreeWidgetItem* item){
    // Each of these opens a dialog: get out of the way first.
    auto then = [this](auto request){
        return [this, request]{
            hide();
            request();
        };
    };

    if(!item || is_folder(item)){
        const QString folder = path_of(item);
        QAction* add = menu->addAction(folder.isEmpty() ? tr("New File...") : tr("New File Here..."));
        add->setEnabled(m_editable);
        connect(add, &QAction::triggered, this, then([this, folder]{ emit new_requested(folder); }));
        return;
    }

    const QString file = path_of(item);
    const bool can_change = m_editable && file != m_start;

    QAction* open = menu->addAction(tr("Open"));
    connect(open, &QAction::triggered, this, [this, file]{ emit file_activated(file); });
    menu->addSeparator();

    QAction* rename = menu->addAction(tr("Rename..."));
    QAction* remove = menu->addAction(tr("Delete..."));
    rename->setEnabled(can_change);
    remove->setEnabled(can_change);

    if(file == m_start){
        menu->setToolTipsVisible(true);
        rename->setToolTip(tr("The start file can't be renamed or deleted"));
        remove->setToolTip(rename->toolTip());
    }

    connect(rename, &QAction::triggered, this, then([this, file]{ emit rename_requested(file); }));
    connect(remove, &QAction::triggered, this, then([this, file]{ emit delete_requested(file); }));
}

void ScriptFilePopup::mousePressEvent(QMouseEvent* event){
    // A click on the button that opened it only closes it; without this the
    // click would reach the button and open it again.
    const QRect anchor(m_anchor->mapToGlobal(QPoint()), m_anchor->size());

    if(!rect().contains(event->position().toPoint()) && anchor.contains(event->globalPosition().toPoint())){
        setAttribute(Qt::WA_NoMouseReplay);
    }

    QFrame::mousePressEvent(event);
}

void ScriptFilePopup::rebuild(){
    m_tree->clear();

    QStringList files = m_files;
    std::sort(files.begin(), files.end(), tree_order);

    QHash<QString, QTreeWidgetItem*> folders;
    const QIcon folder_icon = style()->standardIcon(QStyle::SP_DirIcon);
    const QIcon file_icon = style()->standardIcon(QStyle::SP_FileIcon);

    for(const QString& file : files){
        const QStringList parts = file.split('/');
        QTreeWidgetItem* parent = m_tree->invisibleRootItem();
        QString path;

        for(qsizetype i = 0; i + 1 < parts.size(); ++i){
            path = path.isEmpty() ? parts.at(i) : path + '/' + parts.at(i);

            QTreeWidgetItem* folder = folders.value(path);

            if(!folder){
                folder = new QTreeWidgetItem(parent, {parts.at(i)});
                folder->setIcon(0, folder_icon);
                folder->setData(0, path_role, path);
                folder->setData(0, folder_role, true);
                folder->setExpanded(!m_collapsed.contains(path));
                folders.insert(path, folder);
            }

            parent = folder;
        }

        auto* item = new QTreeWidgetItem(parent);
        item->setIcon(0, file_icon);
        item->setData(0, path_role, file);
        item->setToolTip(0, file);
    }

    update_items();
}

void ScriptFilePopup::update_items(){
    QTreeWidgetItem* current = nullptr;

    for(QTreeWidgetItemIterator it(m_tree); *it; ++it){
        QTreeWidgetItem* item = *it;

        if(is_folder(item)){
            continue;
        }

        const QString file = path_of(item);
        QFont font = m_tree->font();
        font.setBold(m_open.contains(file));

        item->setText(0, label(file));
        item->setFont(0, font);

        if(file == m_current){
            current = item;
        }
    }

    m_tree->setCurrentItem(current);
}

void ScriptFilePopup::on_clicked(QTreeWidgetItem* item){
    if(!item){
        return;
    }

    if(is_folder(item)){
        item->setExpanded(!item->isExpanded());
    }
    else{
        emit file_activated(path_of(item));
    }
}

QString ScriptFilePopup::label(const QString& file) const{
    QString text = file.section('/', -1);

    if(file == m_start){
        text.prepend(QStringLiteral("▶ "));
    }

    if(m_modified.contains(file)){
        text.append(QStringLiteral(" ●"));
    }

    return text;
}
