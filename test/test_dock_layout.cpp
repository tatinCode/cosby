#include "ui/dock_group.h"
#include "ui/dock_height_lock.h"
#include "ui/dock_title_bars.h"
#include "cosby_test.h"

#include <QDockWidget>
#include <QMainWindow>
#include <QtTest>

#include <memory>

// The bottom panels: Timeline and Output, tabbed, as the app has them.
class TestDockLayout : public QObject {
    Q_OBJECT

    private:
        struct window {
            std::unique_ptr<QMainWindow> main = std::make_unique<QMainWindow>();
            QDockWidget* timeline = nullptr;
            QDockWidget* output = nullptr;

            explicit window(bool tabbed){
                main->setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowTabbedDocks);
                main->setCentralWidget(new QWidget);
                main->centralWidget()->setMinimumSize(1, 1);

                timeline = add("Timeline", Qt::BottomDockWidgetArea);
                output = add("Output", tabbed ? Qt::BottomDockWidgetArea : Qt::RightDockWidgetArea);

                if(tabbed){
                    main->tabifyDockWidget(timeline, output);
                    timeline->raise();
                }

                main->resize(1000, 800);
                main->show();
                QVERIFY(QTest::qWaitForWindowExposed(main.get()));

                main->resizeDocks({timeline}, {300}, Qt::Vertical);
                settle();
            }

            QDockWidget* add(const QString& title, Qt::DockWidgetArea area){
                auto* dock = new QDockWidget(title, main.get());
                dock->setObjectName(title);
                dock->setWidget(new QWidget);
                dock->widget()->setMinimumSize(1, 1);
                main->addDockWidget(area, dock);
                return dock;
            }

            static void settle(){
                // Queued updates, then the layout they cause.
                for(int i = 0; i < 3; ++i){
                    QCoreApplication::processEvents();
                    QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest);
                }
            }
        };

    private slots:
        void a_lock_holds_the_height_and_lifting_it_gives_it_back(){
            window w(false);
            DockHeightLock lock(w.main.get(), w.timeline);
            const int free = w.timeline->height();
            QVERIFY(free > 250);

            lock.set_height(60);
            w.settle();

            QVERIFY(lock.is_locked());
            QCOMPARE(w.timeline->widget()->height(), 60);
            QVERIFY(w.timeline->height() < 100);

            lock.set_height(0);
            w.settle();

            QVERIFY(!lock.is_locked());
            QCOMPARE(w.timeline->height(), free);

            // Free again: can be made taller.
            w.main->resizeDocks({w.timeline}, {400}, Qt::Vertical);
            w.settle();
            QCOMPARE(w.timeline->height(), 400);
        }

        void another_tab_gets_the_free_height(){
            window w(true);
            DockTitleBars bars(w.main.get(), {w.timeline, w.output});     // as in the app
            DockHeightLock lock(w.main.get(), w.timeline);
            w.settle();
            const int free = w.timeline->height();

            lock.set_height(60);
            w.settle();
            QVERIFY(lock.is_locked());
            QCOMPARE(w.timeline->widget()->height(), 60);
            QCOMPARE(w.timeline->height(), 60);

            w.output->raise();
            w.settle();
            w.output->raise();
            w.settle();

            QVERIFY(!lock.is_locked());
            QCOMPARE(w.output->height(), free);

            // The user makes Output taller; back on Timeline it's small
            // again, and Output keeps the new height for next time.
            w.main->resizeDocks({w.output}, {450}, Qt::Vertical);
            w.settle();
            const int taller = w.output->height();
            QVERIFY(taller > free + 100);

            w.timeline->raise();
            w.settle();
            QVERIFY(lock.is_locked());
            QVERIFY(w.timeline->height() < 100);

            w.output->raise();
            w.settle();
            QCOMPARE(w.output->height(), taller);

            // Lifted while Timeline shows: the same height.
            w.timeline->raise();
            w.settle();
            lock.set_height(0);
            w.settle();
            QCOMPARE(w.timeline->height(), taller);
        }

        void the_height_waits_for_the_mouse_button(){
            window w(true);
            DockTitleBars bars(w.main.get(), {w.timeline, w.output});
            DockHeightLock lock(w.main.get(), w.timeline);
            lock.set_height(60);
            w.settle();
            QCOMPARE(w.timeline->height(), 60);

            // As a press on the Output tab: it comes to the front while the
            // button is still down.
            QWidget* central = w.main->centralWidget();
            QTest::mousePress(central, Qt::LeftButton, {}, QPoint(5, 5));
            w.output->raise();
            w.settle();
            QVERIFY(w.output->height() < 100);

            QTest::mouseRelease(central, Qt::LeftButton, {}, QPoint(5, 5));
            w.settle();
            QVERIFY(w.output->height() > 250);
        }

        void a_pinned_group_comes_back_together(){
            window w(false);
            w.output->setFloating(true);
            w.settle();

            pin_dock_group(w.main.get(), {w.timeline, w.output}, Qt::BottomDockWidgetArea);
            w.settle();

            QVERIFY(!w.output->isFloating());
            QCOMPARE(w.main->dockWidgetArea(w.output), Qt::BottomDockWidgetArea);
            QVERIFY(w.main->tabifiedDockWidgets(w.timeline).contains(w.output));
            QCOMPARE(w.timeline->features(), QDockWidget::DockWidgetClosable);
            QCOMPARE(w.output->features(), QDockWidget::DockWidgetClosable);

            // Already together: nothing moves.
            pin_dock_group(w.main.get(), {w.timeline, w.output}, Qt::BottomDockWidgetArea);
            w.settle();
            QCOMPARE(w.main->tabifiedDockWidgets(w.timeline), QList<QDockWidget*>({w.output}));
        }

        void a_floating_dock_is_locked_too(){
            window w(false);
            DockHeightLock lock(w.main.get(), w.timeline);

            w.timeline->setFloating(true);
            w.timeline->resize(600, 300);
            w.settle();

            lock.set_height(60);
            w.settle();

            QVERIFY(lock.is_locked());
            QCOMPARE(w.timeline->widget()->height(), 60);
        }

        void a_closed_dock_is_not_locked(){
            window w(false);
            DockHeightLock lock(w.main.get(), w.timeline);

            lock.set_height(60);
            w.settle();
            QVERIFY(lock.is_locked());

            w.timeline->hide();
            w.settle();
            QVERIFY(!lock.is_locked());

            w.timeline->show();
            w.settle();
            QVERIFY(lock.is_locked());
        }

        void tabbed_docks_have_no_title_bar(){
            window w(true);
            DockTitleBars bars(w.main.get(), {w.timeline, w.output});

            QVERIFY(!bars.has_title_bar(w.timeline));
            QVERIFY(!bars.has_title_bar(w.output));

            // Alone in the group: no tabs, so the title bar is back.
            w.output->close();
            w.settle();
            QVERIFY(bars.has_title_bar(w.timeline));

            w.output->show();
            w.settle();
            QVERIFY(!bars.has_title_bar(w.timeline));
            QVERIFY(!bars.has_title_bar(w.output));

            w.output->setFloating(true);
            w.settle();
            QVERIFY(bars.has_title_bar(w.output));
            QVERIFY(bars.has_title_bar(w.timeline));
        }

        void docks_on_their_own_keep_their_title_bar(){
            window w(false);
            DockTitleBars bars(w.main.get(), {w.timeline, w.output});

            QVERIFY(bars.has_title_bar(w.timeline));
            QVERIFY(bars.has_title_bar(w.output));
        }
};

COSBY_TEST(TestDockLayout)
#include "test_dock_layout.moc"
