#include "ui/dock_group.h"

#include <QDockWidget>
#include <QMainWindow>

void pin_dock_group(QMainWindow* window, const QList<QDockWidget*>& docks, Qt::DockWidgetArea area){
    QDockWidget* first = nullptr;

    for(QDockWidget* dock : docks){
        dock->setFeatures(QDockWidget::DockWidgetClosable);

        if(dock->isFloating()){
            dock->setFloating(false);
        }

        if(window->dockWidgetArea(dock) != area){
            window->addDockWidget(area, dock);
        }

        if(!first){
            first = dock;
        }
        else if(!window->tabifiedDockWidgets(first).contains(dock)){
            window->tabifyDockWidget(first, dock);
        }
    }
}
