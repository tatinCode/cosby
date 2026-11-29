#include "ui/plain_script_editor.h"
#include "ui/script_disk_sync.h"
#include "ui/script_title_bar.h"
#include "scripting/script_files.h"
#include "cosby_test.h"

#include <QDir>
#include <QDockWidget>
#include <QFile>
#include <QPlainTextEdit>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QtTest>

#include <memory>

// Other programs changing the scripts folder while cosby has it open.
class TestScriptDiskSync : public QObject {
    Q_OBJECT

    private:
        struct project {
            QTemporaryDir dir;
            std::unique_ptr<QDockWidget> dock = std::make_unique<QDockWidget>();
            ScriptTitleBar* tabs = new ScriptTitleBar(dock.get());
            PlainScriptEditor* editor = new PlainScriptEditor(dock.get());
            ScriptDiskSync sync;

            explicit project(const QMap<QString, QString>& files){
                dock->setTitleBarWidget(tabs);
                dock->setWidget(editor);

                QObject::connect(editor, &ScriptEditor::files_changed, tabs, [this]{
                    QStringList names = editor->files();
                    sort_script_files(names);
                    tabs->set_files(names, "main.js");
                    tabs->set_current(editor->current_file());
                });
                QObject::connect(editor, &ScriptEditor::current_file_changed, tabs, &ScriptTitleBar::set_current);

                for(auto it = files.cbegin(); it != files.cend(); ++it){
                    write(it.key(), it.value());
                }

                editor->set_files(files, "main.js");
                tabs->set_files(editor->files(), "main.js");
                tabs->set_current("main.js");
            }

            void write(const QString& file, const QString& text){
                const QString path = dir.filePath(file);
                QDir().mkpath(QFileInfo(path).absolutePath());
                QFile out(path);
                QVERIFY(out.open(QIODevice::WriteOnly));
                out.write(text.toUtf8());
            }

            ScriptDiskSync::changes update(){
                return sync.update(*editor, *tabs, dir.path(), "main.js");
            }

            void type(const QString& file, const QString& text){
                editor->show_file(file);
                QTextCursor cursor = editor->text_edit()->textCursor();
                cursor.movePosition(QTextCursor::End);
                cursor.insertText(text);
            }
        };

    private slots:
        void nothing_changed_is_nothing_to_do(){
            project p({{"main.js", "a"}, {"fx/b.js", "b"}});

            QVERIFY(!p.update().any());
            QVERIFY(p.update().conflicts.isEmpty());
        }

        void a_changed_file_is_reloaded(){
            project p({{"main.js", "a"}, {"b.js", "b"}});
            p.write("b.js", "b changed\r\n");

            const ScriptDiskSync::changes changes = p.update();

            QCOMPARE(changes.reloaded, QStringList({"b.js"}));
            QVERIFY(changes.any());
            QCOMPARE(p.editor->text("b.js"), QString("b changed\n"));     // read as text
            QVERIFY(!p.editor->is_modified("b.js"));
            QVERIFY(!p.update().any());
        }

        void the_cursor_stays_on_reload(){
            project p({{"main.js", "line one\nline two\nline three\n"}});
            QTextCursor cursor = p.editor->text_edit()->textCursor();
            cursor.setPosition(12);
            p.editor->text_edit()->setTextCursor(cursor);

            p.write("main.js", "line one\nline 2\nline three\n");
            p.update();

            QCOMPARE(p.editor->text_edit()->textCursor().position(), 12);

            // Shorter than where it was: the end.
            p.write("main.js", "x");
            p.update();
            QCOMPARE(p.editor->text_edit()->textCursor().position(), 1);
        }

        void unsaved_changes_are_kept_and_reported_once(){
            project p({{"main.js", "a"}});
            p.type("main.js", "+mine");
            p.write("main.js", "theirs");

            ScriptDiskSync::changes changes = p.update();
            QCOMPARE(changes.conflicts, QStringList({"main.js"}));
            QVERIFY(!changes.any());
            QCOMPARE(p.editor->text("main.js"), QString("a+mine"));
            QVERIFY(p.editor->is_modified("main.js"));

            QVERIFY(p.update().conflicts.isEmpty());

            // Changed again over there: reported again.
            p.write("main.js", "theirs, again");
            QCOMPARE(p.update().conflicts, QStringList({"main.js"}));

            // And saving would ask.
            QCOMPARE(ScriptDiskSync::changed_on_disk(*p.editor, p.dir.path(), {"main.js"}), QStringList({"main.js"}));
        }

        void the_same_text_saved_elsewhere_is_saved(){
            project p({{"main.js", "a"}});
            p.type("main.js", "b");
            p.write("main.js", "ab");

            const ScriptDiskSync::changes changes = p.update();

            QVERIFY(changes.conflicts.isEmpty());
            QVERIFY(!p.editor->is_modified("main.js"));
        }

        void added_and_deleted_files(){
            project p({{"main.js", "a"}, {"old.js", "o"}, {"kept.js", "k"}});
            p.editor->show_file("old.js");
            p.type("kept.js", "+");
            p.editor->show_file("old.js");

            QFile::remove(p.dir.filePath("old.js"));
            QFile::remove(p.dir.filePath("kept.js"));
            QFile::remove(p.dir.filePath("main.js"));
            p.write("fx/new.js", "n");

            const ScriptDiskSync::changes changes = p.update();

            QCOMPARE(changes.added, QStringList({"fx/new.js"}));
            QCOMPARE(changes.removed, QStringList({"old.js"}));
            QCOMPARE(p.editor->text("fx/new.js"), QString("n"));
            // Unsaved changes stay, and so does the start file.
            QVERIFY(p.editor->has_file("kept.js"));
            QVERIFY(p.editor->has_file("main.js"));
            // The next tab is shown, not just any file.
            QCOMPARE(p.editor->current_file(), QString("kept.js"));
        }

        void saving_only_asks_about_changed_files(){
            project p({{"main.js", "a"}, {"b.js", "b"}});
            p.type("main.js", "x");
            p.type("b.js", "y");
            p.write("b.js", "changed");
            QFile::remove(p.dir.filePath("main.js"));   // saving just puts it back

            QCOMPARE(ScriptDiskSync::changed_on_disk(*p.editor, p.dir.path(), {"main.js", "b.js"}), QStringList({"b.js"}));
        }
};

COSBY_TEST(TestScriptDiskSync)
#include "test_script_disk_sync.moc"
