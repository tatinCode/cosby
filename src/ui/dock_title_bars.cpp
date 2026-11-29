#include "ui/dock_title_bars.h"

#include <QAction>
#include <QDockWidget>
#include <QMainWindow>

#include <algorithm>

namespace {
    // Takes the title bar's place. A plain QWidget's size hint is (-1, -1),
    // which QDockWidget would add to the panel's height.
    class no_title_bar : public QWidget {
        public:
            using QWidget::QWidget;

            QSize sizeHint() const override { return {0, 0}; }
    };
}

DockTitleBars::DockTitleBars(QMainWindow* window, const QList<QDockWidget*>& docks) :
    QObject(window),
    m_window(window)
{
    for(QDockWidget* dock : docks){
        m_docks.append(dock);
    }

    // Any dock can join or leave a group, so watch all of them.
    for(QDockWidget* dock : window->findChildren<QDockWidget*>()){
        connect(dock, &QDockWidget::dockLocationChanged, this, &DockTitleBars::schedule_update);
        connect(dock, &QDockWidget::topLevelChanged, this, &DockTitleBars::schedule_update);
        connect(dock->toggleViewAction(), &QAction::toggled, this, &DockTitleBars::schedule_update);
    }

    connect(window, &QMainWindow::tabifiedDockWidgetActivated, this, &DockTitleBars::schedule_update);

    update();
}

void DockTitleBars::update(){
    m_update_pending = false;

    for(QDockWidget* dock : m_docks){
        if(!dock){
            continue;
        }

        const bool hide = is_tabbed(dock);

        if(hide == !has_title_bar(dock)){
            continue;
        }

        if(hide){
            dock->setTitleBarWidget(new no_title_bar(dock));
        }
        else{
            QWidget* empty = dock->titleBarWidget();
            dock->setTitleBarWidget(nullptr);   // back to the usual one
            delete empty;
        }
    }
}

bool DockTitleBars::has_title_bar(const QDockWidget* dock) const{
    return dock->titleBarWidget() == nullptr;
}

bool DockTitleBars::is_tabbed(const QDockWidget* dock) const{
    if(dock->isFloating() || !dock->toggleViewAction()->isChecked()){
        return false;
    }

    // Closed docks keep their place in the group, but there's no tab bar
    // without a second open one.
    const QList<QDockWidget*> group = m_window->tabifiedDockWidgets(const_cast<QDockWidget*>(dock));

    return std::any_of(group.cbegin(), group.cend(), [](const QDockWidget* other){
        return other->toggleViewAction()->isChecked() && !other->isFloating();
    });
}

void DockTitleBars::schedule_update(){
    // Several signals arrive for one move, some before the layout is done.
    if(m_update_pending){
        return;
    }

    m_update_pending = true;
    QMetaObject::invokeMethod(this, &DockTitleBars::update, Qt::QueuedConnection);
}
