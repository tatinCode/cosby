#include "ui/plain_script_editor.h"
#include "ui/script_file_popup.h"
#include "ui/script_tab_close.h"
#include "ui/script_title_bar.h"
#include "scripting/script_files.h"
#include "cosby_test.h"

#include <QDockWidget>
#include <QMainWindow>
#include <QMenu>
#include <QPlainTextEdit>
#include <QSignalSpy>
#include <QTabBar>
#include <QTextCursor>
#include <QToolButton>
#include <QTreeWidget>
#include <QtTest>

#include <memory>

// The Script panel's title bar with an editor, wired as MainWindow does.
class TestScriptTitleBar : public QObject {
    Q_OBJECT

    private:
        struct panel {
            std::unique_ptr<QDockWidget> dock = std::make_unique<QDockWidget>();
            ScriptTitleBar* bar = new ScriptTitleBar(dock.get());
            PlainScriptEditor* editor = new PlainScriptEditor(dock.get());
            QString start = "main.js";

            explicit panel(const QStringList& files){
                dock->setTitleBarWidget(bar);
                dock->setWidget(editor);

                QObject::connect(editor, &ScriptEditor::files_changed, bar, [this]{ update_files(); });
                QObject::connect(editor, &ScriptEditor::current_file_changed, bar, &ScriptTitleBar::set_current);
                QObject::connect(editor, &ScriptEditor::modified_changed, bar, [this]{
                    bar->set_modified(editor->modified_files());
                });
                QObject::connect(bar, &ScriptTitleBar::file_activated, editor, &ScriptEditor::show_file);

                QMap<QString, QString> texts;
                for(const QString& file : files){
                    texts.insert(file, "// " + file);
                }

                editor->set_files(texts, start);
                update_files();
            }

            void update_files(){
                QStringList files = editor->files();
                sort_script_files(files);
                bar->set_files(files, start);
                bar->set_current(editor->current_file());
            }

            QStringList tabs() const{
                QStringList texts;
                for(int i = 0; i < bar->tab_bar()->count(); ++i){
                    texts << bar->tab_bar()->tabText(i);
                }
                return texts;
            }

            void type(const QString& file, const QString& text){
                editor->show_file(file);
                QTextCursor cursor = editor->text_edit()->textCursor();
                cursor.movePosition(QTextCursor::End);
                cursor.insertText(text);
            }
        };

        // Close hooks that answer `answer` and save to / read from `disk`.
        struct fake_disk {
            QMap<QString, QString> files;
            QMessageBox::StandardButton answer = QMessageBox::Cancel;
            QStringList asked;
            QStringList saved;

            script_tab_close_hooks hooks(ScriptEditor& editor){
                return {
                    [this](const QStringList& modified){ asked = modified; return answer; },
                    [this, &editor](const QStringList& names){
                        for(const QString& name : names){
                            files.insert(name, editor.text(name));
                            editor.mark_saved(name, editor.text(name));
                        }
                        saved = names;
                        return true;
                    },
                    [this](const QString& name) -> std::optional<QString> {
                        if(!files.contains(name)){
                            return std::nullopt;
                        }
                        return files.value(name);
                    },
                };
            }
        };

        static QStringList tree_rows(QTreeWidgetItem* parent, const QString& indent = QString()){
            QStringList rows;
            for(int i = 0; i < parent->childCount(); ++i){
                QTreeWidgetItem* item = parent->child(i);
                rows << indent + item->text(0) + (item->font(0).bold() ? " (open)" : "");
                rows << tree_rows(item, indent + "  ");
            }
            return rows;
        }

        static QAction* action(QMenu& menu, const QString& text){
            for(QAction* a : menu.actions()){
                if(a->text() == text){
                    return a;
                }
            }
            return nullptr;
        }

    private slots:
        void a_shown_file_gets_a_tab_next_to_the_current_one(){
            panel p({"main.js", "a.js", "b.js"});
            QCOMPARE(p.tabs(), QStringList({"▶ main.js"}));
            QVERIFY(!p.bar->tab_bar()->tabsClosable());     // the only one

            p.editor->show_file("a.js");
            p.editor->show_file("main.js");
            p.editor->show_file("b.js");

            QCOMPARE(p.bar->open_files(), QStringList({"main.js", "b.js", "a.js"}));
            QCOMPARE(p.bar->tab_bar()->currentIndex(), 1);
            QVERIFY(p.bar->tab_bar()->tabsClosable());
        }

        void clicking_a_tab_shows_its_file(){
            panel p({"main.js", "a.js"});
            p.editor->show_file("a.js");

            QSignalSpy spy(p.bar, &ScriptTitleBar::file_activated);
            p.bar->tab_bar()->setCurrentIndex(0);   // as a click does

            QCOMPARE(spy.size(), 1);
            QCOMPARE(p.editor->current_file(), QString("main.js"));
        }

        void tabs_have_their_marks_and_folders_when_names_clash(){
            panel p({"main.js", "stars.js", "fx/stars.js", "fx/moon.js"});
            p.editor->show_file("stars.js");
            p.editor->show_file("fx/stars.js");
            p.editor->show_file("fx/moon.js");
            p.type("fx/moon.js", "x");

            QCOMPARE(p.tabs(), QStringList({"▶ main.js", "stars.js", "stars.js · fx", "moon.js ●"}));
            QVERIFY(p.bar->tab_bar()->tabToolTip(3).contains("fx/moon.js"));
            QVERIFY(p.bar->tab_bar()->tabToolTip(3).contains("Unsaved changes"));
        }

        void closing_shows_the_next_tab(){
            panel p({"main.js", "a.js", "b.js"});
            p.editor->show_file("a.js");
            p.editor->show_file("b.js");
            p.editor->show_file("a.js");
            fake_disk disk;

            QVERIFY(close_script_tabs(*p.editor, *p.bar, {"a.js"}, disk.hooks(*p.editor)));

            QCOMPARE(p.bar->open_files(), QStringList({"main.js", "b.js"}));
            QCOMPARE(p.editor->current_file(), QString("b.js"));
            QVERIFY(disk.asked.isEmpty());      // nothing unsaved

            // The file is still there, just without a tab.
            QVERIFY(p.editor->has_file("a.js"));
        }

        void the_last_tab_stays(){
            panel p({"main.js", "a.js"});
            p.editor->show_file("a.js");
            fake_disk disk;

            QVERIFY(close_script_tabs(*p.editor, *p.bar, {"main.js", "a.js"}, disk.hooks(*p.editor)));
            QCOMPARE(p.bar->open_files(), QStringList({"a.js"}));

            QVERIFY(!close_script_tabs(*p.editor, *p.bar, {"a.js"}, disk.hooks(*p.editor)));
            QCOMPARE(p.bar->open_files(), QStringList({"a.js"}));
        }

        void cancel_keeps_the_tab_and_the_changes(){
            panel p({"main.js", "a.js"});
            p.type("a.js", "x");
            fake_disk disk;
            disk.answer = QMessageBox::Cancel;

            QVERIFY(!close_script_tabs(*p.editor, *p.bar, {"a.js"}, disk.hooks(*p.editor)));

            QCOMPARE(disk.asked, QStringList({"a.js"}));
            QCOMPARE(p.bar->open_files(), QStringList({"main.js", "a.js"}));
            QCOMPARE(p.editor->current_file(), QString("a.js"));
            QVERIFY(p.editor->is_modified("a.js"));
        }

        void save_writes_and_closes(){
            panel p({"main.js", "a.js"});
            p.type("a.js", "x");
            fake_disk disk;
            disk.answer = QMessageBox::Save;

            QVERIFY(close_script_tabs(*p.editor, *p.bar, {"a.js"}, disk.hooks(*p.editor)));

            QCOMPARE(disk.saved, QStringList({"a.js"}));
            QCOMPARE(disk.files.value("a.js"), QString("// a.jsx"));
            QCOMPARE(p.bar->open_files(), QStringList({"main.js"}));
            QVERIFY(!p.editor->is_modified("a.js"));
        }

        void discard_goes_back_to_the_disk(){
            panel p({"main.js", "a.js", "new.js"});
            p.editor->show_file("new.js");
            p.type("a.js", "x");
            p.type("new.js", "y");
            fake_disk disk;
            disk.files.insert("a.js", "on disk");   // new.js was never saved
            disk.answer = QMessageBox::Discard;

            QVERIFY(close_script_tabs(*p.editor, *p.bar, {"a.js", "new.js"}, disk.hooks(*p.editor)));

            QCOMPARE(disk.asked, QStringList({"a.js", "new.js"}));
            QCOMPARE(p.editor->text("a.js"), QString("on disk"));
            QVERIFY(!p.editor->is_modified("a.js"));
            QVERIFY(!p.editor->has_file("new.js"));
            QCOMPARE(p.bar->open_files(), QStringList({"main.js"}));
            QCOMPARE(p.editor->current_file(), QString("main.js"));
        }

        void close_others_keeps_one(){
            panel p({"main.js", "a.js", "b.js"});
            p.editor->show_file("a.js");
            p.editor->show_file("b.js");

            QSignalSpy spy(p.bar, &ScriptTitleBar::close_requested);
            QMenu menu;
            p.bar->fill_tab_menu(&menu, 1);     // a.js
            action(menu, "Close Others")->trigger();

            QCOMPARE(spy.at(0).at(0).toStringList(), QStringList({"main.js", "b.js"}));

            fake_disk disk;
            QVERIFY(close_script_tabs(*p.editor, *p.bar, spy.at(0).at(0).toStringList(), disk.hooks(*p.editor)));
            QCOMPARE(p.bar->open_files(), QStringList({"a.js"}));
            QCOMPARE(p.editor->current_file(), QString("a.js"));
        }

        void the_start_file_cant_be_renamed_or_deleted(){
            panel p({"main.js", "a.js"});
            p.editor->show_file("a.js");

            QMenu start_menu;
            p.bar->fill_tab_menu(&start_menu, 0);
            QVERIFY(!action(start_menu, "Rename...")->isEnabled());
            QVERIFY(!action(start_menu, "Delete...")->isEnabled());

            QMenu menu;
            p.bar->fill_tab_menu(&menu, 1);
            QSignalSpy rename(p.bar, &ScriptTitleBar::rename_requested);
            QSignalSpy remove(p.bar, &ScriptTitleBar::delete_requested);
            action(menu, "Rename...")->trigger();
            action(menu, "Delete...")->trigger();
            QCOMPARE(rename.at(0).at(0).toString(), QString("a.js"));
            QCOMPARE(remove.at(0).at(0).toString(), QString("a.js"));

            p.bar->set_editable(false);     // no project
            QMenu locked;
            p.bar->fill_tab_menu(&locked, 1);
            QVERIFY(!action(locked, "Rename...")->isEnabled());
        }

        void renamed_and_deleted_files_update_their_tabs(){
            panel p({"main.js", "a.js", "b.js"});
            p.editor->show_file("a.js");
            p.editor->show_file("b.js");
            p.editor->show_file("a.js");

            // As MainWindow renames: the tab first, so it keeps its place.
            p.bar->rename_tab("a.js", "fx/z.js");
            p.editor->rename_file("a.js", "fx/z.js");
            QCOMPARE(p.bar->open_files(), QStringList({"main.js", "fx/z.js", "b.js"}));
            QCOMPARE(p.bar->current(), QString("fx/z.js"));

            // And deletes: the next tab is shown first.
            p.editor->show_file(p.bar->tab_after_closing({"fx/z.js"}));
            p.editor->remove_file("fx/z.js");
            QCOMPARE(p.bar->open_files(), QStringList({"main.js", "b.js"}));
            QCOMPARE(p.editor->current_file(), QString("b.js"));
        }

        void saved_tabs_come_back(){
            panel p({"main.js", "a.js", "b.js"});

            p.bar->set_open_files({"b.js", "gone.js", "a.js", "b.js"});

            // Unknown files left out; the current one keeps its tab.
            QCOMPARE(p.bar->open_files(), QStringList({"b.js", "a.js", "main.js"}));
            QCOMPARE(p.bar->tab_bar()->currentIndex(), 2);
        }

        void ctrl_tab_order_wraps_around(){
            panel p({"main.js", "a.js", "b.js"});
            p.editor->show_file("a.js");
            p.editor->show_file("b.js");

            QCOMPARE(p.bar->neighbour(1), QString("main.js"));
            QCOMPARE(p.bar->neighbour(-1), QString("a.js"));
        }

        void the_files_popup_shows_the_folders(){
            panel p({"main.js", "b.js", "A.js", "fx/stars.js", "fx/deep/x.js"});
            p.editor->show_file("fx/stars.js");
            p.type("b.js", "x");

            ScriptFilePopup* popup = p.bar->file_popup();

            QCOMPARE(tree_rows(popup->tree()->invisibleRootItem()), QStringList({
                "fx",
                "  deep",
                "    x.js",
                "  stars.js (open)",
                "A.js",
                "b.js ● (open)",
                "▶ main.js (open)",
            }));
            QCOMPARE(popup->tree()->currentItem()->text(0), QString("b.js ●"));
        }

        void picking_in_the_popup_opens_a_tab_and_stays_open(){
            panel p({"main.js", "a.js"});
            p.dock->show();
            QVERIFY(QTest::qWaitForWindowExposed(p.dock.get()));

            p.bar->files_button()->click();
            ScriptFilePopup* popup = p.bar->file_popup();
            QVERIFY(popup->isVisible());

            QTreeWidget* tree = popup->tree();
            QTreeWidgetItem* item = tree->topLevelItem(0);
            QCOMPARE(item->text(0), QString("a.js"));
            QTest::mouseClick(tree->viewport(), Qt::LeftButton, {}, tree->visualItemRect(item).center());

            QCOMPARE(p.editor->current_file(), QString("a.js"));
            QCOMPARE(p.bar->open_files(), QStringList({"main.js", "a.js"}));
            QVERIFY(popup->isVisible());

            QTest::keyClick(tree, Qt::Key_Escape);
            QVERIFY(!popup->isVisible());
        }

        void the_popup_menu_makes_files_in_folders(){
            panel p({"main.js", "fx/a.js"});
            ScriptFilePopup* popup = p.bar->file_popup();
            QSignalSpy spy(p.bar, &ScriptTitleBar::new_requested);

            QMenu folder_menu;
            popup->fill_menu(&folder_menu, popup->tree()->topLevelItem(0));
            action(folder_menu, "New File Here...")->trigger();
            QCOMPARE(spy.at(0).at(0).toString(), QString("fx"));

            QMenu start_menu;
            popup->fill_menu(&start_menu, popup->tree()->topLevelItem(1));
            QVERIFY(!action(start_menu, "Rename...")->isEnabled());
            QVERIFY(!action(start_menu, "Delete...")->isEnabled());

            QMenu empty_menu;
            popup->fill_menu(&empty_menu, nullptr);
            action(empty_menu, "New File...")->trigger();
            QCOMPARE(spy.at(1).at(0).toString(), QString());
        }

        void new_is_right_after_the_last_tab(){
            QMainWindow window;
            auto* dock = new QDockWidget(&window);
            auto* bar = new ScriptTitleBar(dock);
            dock->setTitleBarWidget(bar);
            dock->setWidget(new QWidget);
            window.addDockWidget(Qt::RightDockWidgetArea, dock);
            window.resize(1200, 600);
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            window.resizeDocks({dock}, {800}, Qt::Horizontal);

            bar->set_files({"main.js", "a.js", "b.js"}, "main.js");

            for(const QStringList& open : {QStringList{"main.js"}, QStringList{"main.js", "a.js", "b.js"}}){
                bar->set_current("main.js");
                bar->set_open_files(open);
                // Right after the last tab itself, not after empty tab bar.
                QTabBar* tabs = bar->tab_bar();
                QTRY_COMPARE(bar->new_button()->x(), tabs->x() + tabs->tabRect(tabs->count() - 1).right() + 1);
            }
        }

        void the_popped_out_editor_goes_full_screen(){
            QMainWindow window;
            auto* dock = new QDockWidget(&window);
            auto* bar = new ScriptTitleBar(dock);
            dock->setTitleBarWidget(bar);
            dock->setWidget(new QWidget);
            window.addDockWidget(Qt::RightDockWidgetArea, dock);
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));

            // Docked: nothing to make full screen.
            QVERIFY(bar->full_screen_button()->isHidden());
            bar->toggle_full_screen();
            QVERIFY(!dock->isFullScreen());

            bar->float_button()->click();
            QVERIFY(dock->isFloating());
            dock->setGeometry(100, 100, 400, 300);
            QVERIFY(!bar->full_screen_button()->isHidden());
            QVERIFY(bar->full_screen_button()->toolTip().contains("Full screen"));

            bar->full_screen_button()->click();
            QTRY_VERIFY(dock->isFullScreen());
            QVERIFY(bar->full_screen_button()->toolTip().contains("Exit"));

            bar->toggle_full_screen();      // F11
            QTRY_VERIFY(!dock->isFullScreen());
            QCOMPARE(dock->geometry(), QRect(100, 100, 400, 300));

            // Put back while full screen: docked, and not full screen.
            bar->toggle_full_screen();
            QTRY_VERIFY(dock->isFullScreen());
            bar->float_button()->click();
            QVERIFY(!dock->isFloating());
            QVERIFY(!dock->isFullScreen());
            QVERIFY(bar->full_screen_button()->isHidden());
        }

        void the_float_button_says_which_way(){
            QMainWindow window;
            auto* dock = new QDockWidget(&window);
            auto* bar = new ScriptTitleBar(dock);
            dock->setTitleBarWidget(bar);
            window.addDockWidget(Qt::RightDockWidgetArea, dock);
            QVERIFY(bar->float_button()->toolTip().contains("own window"));

            bar->float_button()->click();
            QVERIFY(dock->isFloating());
            QVERIFY(bar->float_button()->toolTip().contains("back"));
        }
};

COSBY_TEST(TestScriptTitleBar)
#include "test_script_title_bar.moc"
