#include "ui/dock_height_lock.h"

#include <QDockWidget>
#include <QApplication>
#include <QEvent>
#include <QMainWindow>
#include <QMouseEvent>
#include <QTabBar>

#include <algorithm>
#include <cstdlib>

DockHeightLock::DockHeightLock(QMainWindow* window, QDockWidget* dock) :
    QObject(dock),
    m_window(window),
    m_dock(dock)
{
    // Tab switches show up as visibility changes of the docks involved.
    for(QDockWidget* other : window->findChildren<QDockWidget*>()){
        m_shown.insert(other, other->isVisible());

        connect(other, &QDockWidget::visibilityChanged, this, [this, other](bool visible){
            m_shown.insert(other, visible);
            schedule_update();
        });
        connect(other, &QDockWidget::dockLocationChanged, this, &DockHeightLock::schedule_update);
        connect(other, &QDockWidget::topLevelChanged, this, &DockHeightLock::schedule_update);
        other->installEventFilter(this);
    }

    connect(window, &QMainWindow::tabifiedDockWidgetActivated, this, &DockHeightLock::schedule_update);
}

void DockHeightLock::set_height(int height){
    height = std::max(0, height);

    if(height == m_height){
        return;
    }

    m_height = height;

    if(m_locked){
        unlock();
    }

    update();
}

int DockHeightLock::height() const{
    return m_height;
}

bool DockHeightLock::is_locked() const{
    return m_locked;
}

int DockHeightLock::free_height() const{
    return m_free_height;
}

void DockHeightLock::set_free_height(int height){
    m_free_height = std::max(0, height);
}

void DockHeightLock::update(){
    m_update_pending = false;

    if(QGuiApplication::mouseButtons() != Qt::NoButton){
        wait_for_release();
        return;
    }

    QDockWidget* shown = front();

    if(m_height > 0 && shown == m_dock){
        m_restore_pending = false;

        if(!m_locked){
            lock();
        }

        return;
    }

    if(m_locked){
        unlock();
    }

    if(m_restore_pending && shown){
        restore_free_height();
    }
}

bool DockHeightLock::eventFilter(QObject* watched, QEvent* event){
    // A move without buttons too: the release may have gone to another app.
    if(m_waiting_for_release
            && (event->type() == QEvent::MouseButtonRelease || event->type() == QEvent::MouseMove)
            && static_cast<QMouseEvent*>(event)->buttons() == Qt::NoButton){
        m_waiting_for_release = false;
        qApp->removeEventFilter(this);
        schedule_update();
    }

    // The height the user gives the panel while it's free. Resizes while
    // locked, or before the free height is back, are the lock's doing.
    if(event->type() == QEvent::Resize && !m_locked && !m_restore_pending && in_group(watched)){
        const auto* dock = static_cast<QDockWidget*>(watched);

        if(is_shown(dock)){
            m_free_height = dock->height() + tab_bar_height(dock);
        }
    }

    return QObject::eventFilter(watched, event);
}

bool DockHeightLock::in_group(const QObject* dock) const{
    if(dock == m_dock){
        return true;
    }

    return !m_dock->isFloating()
        && m_window->tabifiedDockWidgets(m_dock).contains(qobject_cast<const QDockWidget*>(dock));
}

QDockWidget* DockHeightLock::front() const{
    if(is_shown(m_dock)){
        return m_dock;
    }

    if(m_dock->isFloating()){
        return nullptr;
    }

    for(QDockWidget* other : m_window->tabifiedDockWidgets(m_dock)){
        if(is_shown(other) && !other->isFloating()){
            return other;
        }
    }

    return nullptr;
}

bool DockHeightLock::is_shown(const QDockWidget* dock) const{
    return dock->isVisible() && m_shown.value(dock, true);
}

void DockHeightLock::schedule_update(){
    // Several signals arrive for one tab switch, some before the layout is done.
    if(m_update_pending){
        return;
    }

    m_update_pending = true;
    QMetaObject::invokeMethod(this, &DockHeightLock::update, Qt::QueuedConnection);
}

void DockHeightLock::wait_for_release(){
    if(m_waiting_for_release){
        return;
    }

    // The release may land on any widget, or on none of the docks.
    m_waiting_for_release = true;
    qApp->installEventFilter(this);
}

void DockHeightLock::lock(){
    QWidget* content = m_dock->widget();

    if(!content){
        return;
    }

    if(m_free_height <= 0){
        m_free_height = m_dock->height() + tab_bar_height(m_dock);
    }

    m_min_height = content->minimumHeight();
    m_max_height = content->maximumHeight();
    m_locked = true;

    content->setFixedHeight(m_height);
}

void DockHeightLock::unlock(){
    m_locked = false;
    m_restore_pending = true;

    if(QWidget* content = m_dock->widget()){
        content->setMinimumHeight(m_min_height);
        content->setMaximumHeight(m_max_height);
    }
}

void DockHeightLock::restore_free_height(){
    m_restore_pending = false;

    QDockWidget* shown = front();

    if(!shown || m_free_height <= 0){
        return;
    }

    if(shown->isFloating()){
        shown->resize(shown->width(), m_free_height);
    }
    else{
        m_window->resizeDocks({shown}, {m_free_height}, Qt::Vertical);
    }
}

int DockHeightLock::tab_bar_height(const QDockWidget* dock) const{
    // The window's tab bars are its own children; the group's is the one
    // right above or below the dock, just as wide.
    const QRect area = dock->geometry();

    for(const QTabBar* bar : m_window->findChildren<QTabBar*>(Qt::FindDirectChildrenOnly)){
        const QRect r = bar->geometry();

        if(!bar->isVisible() || r.left() != area.left() || r.width() != area.width()){
            continue;
        }

        if(std::abs(r.bottom() + 1 - area.top()) <= 1 || std::abs(area.bottom() + 1 - r.top()) <= 1){
            return r.height();
        }
    }

    return 0;
}
