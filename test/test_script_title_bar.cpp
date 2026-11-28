#include "ui/script_title_bar.h"
#include "cosby_test.h"

#include <QDockWidget>
#include <QMenu>
#include <QSignalSpy>
#include <QToolButton>
#include <QtTest>

class TestScriptTitleBar : public QObject {
    Q_OBJECT

    private:
        static QStringList entries(const ScriptTitleBar& bar){
            QStringList texts;

            for(const QAction* action : bar.file_button()->menu()->actions()){
                texts << action->text() + (action->isChecked() ? " <" : "");
            }

            return texts;
        }

        static QAction* more(const ScriptTitleBar& bar, int index){
            return bar.more_button()->menu()->actions().at(index);
        }

    private slots:
        void lists_the_files_with_their_marks(){
            QDockWidget dock;
            ScriptTitleBar bar(&dock);

            bar.set_files({"fx/stars.js", "main.js"}, "main.js");
            bar.set_current("fx/stars.js");
            bar.set_modified({"fx/stars.js"});

            QCOMPARE(entries(bar), QStringList({"fx/stars.js ● <", "▶ main.js"}));
            QCOMPARE(bar.file_button()->text(), QString("fx/stars.js ●"));
            QVERIFY(bar.file_button()->toolTip().contains("Unsaved changes"));

            bar.set_modified({});
            bar.set_current("main.js");
            QCOMPARE(entries(bar), QStringList({"fx/stars.js", "▶ main.js <"}));
            QCOMPARE(bar.file_button()->text(), QString("▶ main.js"));
        }

        void picking_a_file_asks_for_it(){
            QDockWidget dock;
            ScriptTitleBar bar(&dock);
            bar.set_files({"a.js", "b.js"}, "a.js");
            bar.set_current("a.js");

            QSignalSpy spy(&bar, &ScriptTitleBar::file_activated);
            bar.file_button()->menu()->actions().at(1)->trigger();

            QCOMPARE(spy.size(), 1);
            QCOMPARE(spy.at(0).at(0).toString(), QString("b.js"));
        }

        void the_start_file_cant_be_renamed_or_deleted(){
            QDockWidget dock;
            ScriptTitleBar bar(&dock);
            bar.set_files({"a.js", "main.js"}, "main.js");

            bar.set_current("main.js");
            QVERIFY(!more(bar, 0)->isEnabled());
            QVERIFY(!more(bar, 1)->isEnabled());

            bar.set_current("a.js");
            QVERIFY(more(bar, 0)->isEnabled());

            QSignalSpy rename(&bar, &ScriptTitleBar::rename_requested);
            QSignalSpy remove(&bar, &ScriptTitleBar::delete_requested);
            more(bar, 0)->trigger();
            more(bar, 1)->trigger();
            QCOMPARE(rename.at(0).at(0).toString(), QString("a.js"));
            QCOMPARE(remove.at(0).at(0).toString(), QString("a.js"));
        }

        void nothing_changes_without_a_project(){
            QDockWidget dock;
            ScriptTitleBar bar(&dock);
            bar.set_files({"a.js", "main.js"}, "main.js");
            bar.set_current("a.js");

            bar.set_editable(false);

            QVERIFY(!more(bar, 0)->isEnabled());
            QVERIFY(!more(bar, 1)->isEnabled());

            // Still possible to look at another file.
            QVERIFY(bar.file_button()->isEnabled());
        }
};

COSBY_TEST(TestScriptTitleBar)
#include "test_script_title_bar.moc"
