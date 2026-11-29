#include "ui/plain_script_editor.h"
#include "cosby_test.h"

#include <QPlainTextEdit>
#include <QSignalSpy>
#include <QTextCursor>
#include <QtTest>

class TestScriptEditor : public QObject {
    Q_OBJECT

    private:
        static void type(PlainScriptEditor& editor, const QString& text){
            QTextCursor cursor = editor.text_edit()->textCursor();
            cursor.movePosition(QTextCursor::End);
            cursor.insertText(text);
        }

    private slots:
        void reload_keeps_the_cursor(){
            PlainScriptEditor editor;
            editor.set_files({{"main.js", "one\ntwo\nthree\n"}, {"b.js", "bee"}}, "main.js");

            QTextCursor cursor = editor.text_edit()->textCursor();
            cursor.setPosition(6);
            editor.text_edit()->setTextCursor(cursor);

            editor.reload_file("main.js", "one\nTWO\nthree\n");

            QCOMPARE(editor.text("main.js"), QString("one\nTWO\nthree\n"));
            QVERIFY(!editor.is_modified("main.js"));
            QCOMPARE(editor.text_edit()->textCursor().position(), 6);

            // A file that isn't there yet is added.
            editor.reload_file("new.js", "n");
            QVERIFY(editor.has_file("new.js"));
        }

        void starts_empty_and_unmodified(){
            PlainScriptEditor editor;

            QCOMPARE(editor.text(), QString());
            QVERIFY(!editor.is_modified());
        }

        void set_text_is_unmodified_and_clears_undo(){
            PlainScriptEditor editor;
            QSignalSpy spy(&editor, &ScriptEditor::modified_changed);

            editor.set_text("let a = 1;\n");

            QCOMPARE(editor.text(), QString("let a = 1;\n"));
            QCOMPARE(editor.saved_text(), QString("let a = 1;\n"));
            QVERIFY(!editor.is_modified());
            QCOMPARE(spy.count(), 0);
            QVERIFY(!editor.text_edit()->document()->isUndoAvailable());
        }

        void typing_marks_modified_once(){
            PlainScriptEditor editor;
            editor.set_text("a");

            QSignalSpy spy(&editor, &ScriptEditor::modified_changed);

            type(editor, "b");
            type(editor, "c");

            QCOMPARE(editor.text(), QString("abc"));
            QVERIFY(editor.is_modified());
            QCOMPARE(spy.count(), 1);
            QCOMPARE(spy.at(0).at(1).toBool(), true);
        }

        void undo_back_to_saved_text_is_unmodified(){
            PlainScriptEditor editor;
            editor.set_text("a");

            type(editor, "b");
            QVERIFY(editor.is_modified());

            editor.text_edit()->undo();

            QCOMPARE(editor.text(), QString("a"));
            QVERIFY(!editor.is_modified());
        }

        void mark_saved_clears_modified(){
            PlainScriptEditor editor;
            editor.set_text("a");
            type(editor, "b");

            QSignalSpy spy(&editor, &ScriptEditor::modified_changed);

            editor.mark_saved(editor.text());

            QVERIFY(!editor.is_modified());
            QCOMPARE(editor.saved_text(), QString("ab"));
            QCOMPARE(spy.count(), 1);
            QCOMPARE(spy.at(0).at(1).toBool(), false);
        }

        void mark_saved_with_older_text_stays_modified(){
            // Text changed after it was written: still unsaved.
            PlainScriptEditor editor;
            editor.set_text("a");
            type(editor, "b");

            const QString written = editor.text();
            type(editor, "c");

            editor.mark_saved(written);

            QVERIFY(editor.is_modified());
        }

        void set_text_over_modified_resets(){
            PlainScriptEditor editor;
            editor.set_text("a");
            type(editor, "b");

            QSignalSpy spy(&editor, &ScriptEditor::modified_changed);

            editor.set_text("other project");

            QVERIFY(!editor.is_modified());
            QCOMPARE(editor.text(), QString("other project"));
            QCOMPARE(spy.count(), 1);
        }

        void restore_state_keeps_files_and_unsaved_changes(){
            PlainScriptEditor old_editor;
            old_editor.set_files({{"main.js", "on disk"}, {"fx/stars.js", "stars"}}, "fx/stars.js");
            old_editor.show_file("main.js");
            old_editor.text_edit()->setPlainText("edited");
            old_editor.show_errors({ScriptError{1, 0, "boom", false, "fx/stars.js"}});

            PlainScriptEditor editor;
            editor.restore_state(old_editor);

            QCOMPARE(editor.files(), QStringList({"fx/stars.js", "main.js"}));
            QCOMPARE(editor.current_file(), QString("main.js"));
            QCOMPARE(editor.text(), QString("edited"));
            QCOMPARE(editor.saved_text(), QString("on disk"));
            QCOMPARE(editor.text_edit()->toPlainText(), QString("edited"));
            QCOMPARE(editor.modified_files(), QStringList{"main.js"});
            QCOMPARE(editor.errors().size(), 1);
            QCOMPARE(editor.errors().first().file, QString("fx/stars.js"));

            editor.text_edit()->setPlainText("on disk");
            QVERIFY(!editor.is_modified());
        }

        void sync_calls_back_immediately(){
            PlainScriptEditor editor;
            bool called = false;

            editor.sync([&called]{ called = true; });

            QVERIFY(called);
        }

        void show_errors_highlights_valid_lines_only(){
            PlainScriptEditor editor;
            editor.set_text("one\ntwo\nthree\n");

            editor.show_errors({{2, 0, "bad"}, {99, 0, "out of range"}});
            QCOMPARE(editor.text_edit()->extraSelections().size(), 1);
            QCOMPARE(editor.text_edit()->extraSelections().first().cursor.blockNumber(), 1);

            editor.show_errors({});
            QVERIFY(editor.text_edit()->extraSelections().isEmpty());
        }

        void warnings_are_marked_differently_from_errors(){
            PlainScriptEditor editor;
            editor.set_text("one\ntwo\n");

            editor.show_errors({{1, 0, "bad"}, {2, 0, "a.png: image not found", true}});

            const auto selections = editor.text_edit()->extraSelections();
            QCOMPARE(selections.size(), 2);
            QCOMPARE(selections[1].format.toolTip(), QString("a.png: image not found"));
            QVERIFY(selections[0].format.background() != selections[1].format.background());
        }

        void go_to_line_moves_cursor(){
            PlainScriptEditor editor;
            editor.set_text("one\ntwo\nthree\n");

            editor.go_to_line(3, 2);

            QCOMPARE(editor.text_edit()->textCursor().blockNumber(), 2);
            QCOMPARE(editor.text_edit()->textCursor().positionInBlock(), 1);

            editor.go_to_line(0);   // invalid: ignored
            QCOMPARE(editor.text_edit()->textCursor().blockNumber(), 2);
        }

        void starts_with_an_empty_main_js(){
            PlainScriptEditor editor;

            QCOMPARE(editor.files(), QStringList({"main.js"}));
            QCOMPARE(editor.current_file(), QString("main.js"));
        }

        void set_files_replaces_every_file(){
            PlainScriptEditor editor;
            QSignalSpy files(&editor, &ScriptEditor::files_changed);
            QSignalSpy current(&editor, &ScriptEditor::current_file_changed);

            editor.set_files({{"main.js", "a"}, {"fx/stars.js", "b"}}, "fx/stars.js");

            QCOMPARE(editor.files(), QStringList({"fx/stars.js", "main.js"}));
            QCOMPARE(editor.current_file(), QString("fx/stars.js"));
            QCOMPARE(editor.text(), QString("b"));
            QCOMPARE(editor.text_edit()->toPlainText(), QString("b"));
            QCOMPARE(editor.text("main.js"), QString("a"));
            QVERIFY(editor.modified_files().isEmpty());
            QCOMPARE(files.size(), 1);
            QCOMPARE(current.size(), 1);

            // An unknown current file falls back to the first one.
            editor.set_files({{"story.js", "c"}}, "nope.js");
            QCOMPARE(editor.files(), QStringList({"story.js"}));
            QCOMPARE(editor.current_file(), QString("story.js"));
            QCOMPARE(editor.text_edit()->toPlainText(), QString("c"));

            editor.set_files({}, QString());
            QCOMPARE(editor.files(), QStringList({"main.js"}));
        }

        void switching_files_keeps_text_and_undo(){
            PlainScriptEditor editor;
            editor.set_files({{"a.js", "one"}, {"b.js", "two"}}, "a.js");

            type(editor, "!");
            editor.show_file("b.js");

            QCOMPARE(editor.text_edit()->toPlainText(), QString("two"));
            QCOMPARE(editor.text("a.js"), QString("one!"));
            QVERIFY(editor.is_modified("a.js"));
            QVERIFY(!editor.is_modified());

            editor.show_file("a.js");
            QCOMPARE(editor.text_edit()->toPlainText(), QString("one!"));

            editor.text_edit()->undo();
            QCOMPARE(editor.text(), QString("one"));
            QVERIFY(!editor.is_modified("a.js"));
        }

        void modified_changed_names_the_file(){
            PlainScriptEditor editor;
            editor.set_files({{"a.js", "one"}, {"b.js", "two"}}, "b.js");
            QSignalSpy spy(&editor, &ScriptEditor::modified_changed);

            type(editor, "!");

            QCOMPARE(spy.size(), 1);
            QCOMPARE(spy.at(0).at(0).toString(), QString("b.js"));
            QCOMPARE(spy.at(0).at(1).toBool(), true);
            QCOMPARE(editor.modified_files(), QStringList({"b.js"}));

            editor.mark_saved("b.js", "two!");
            QCOMPARE(spy.size(), 2);
            QCOMPARE(spy.at(1).at(1).toBool(), false);
        }

        void add_file_does_not_show_it(){
            PlainScriptEditor editor;
            editor.set_text("main");
            QSignalSpy files(&editor, &ScriptEditor::files_changed);

            editor.add_file("fx/new.js", "export function f(){}\n");

            QCOMPARE(files.size(), 1);
            QVERIFY(editor.has_file("fx/new.js"));
            QVERIFY(!editor.is_modified("fx/new.js"));
            QCOMPARE(editor.current_file(), QString("main.js"));
            QCOMPARE(editor.text_edit()->toPlainText(), QString("main"));

            editor.show_file("fx/new.js");
            QCOMPARE(editor.text_edit()->toPlainText(), QString("export function f(){}\n"));
        }

        void rename_keeps_text_and_marks(){
            PlainScriptEditor editor;
            editor.set_files({{"a.js", "one\ntwo\n"}, {"b.js", "x"}}, "a.js");
            type(editor, "three");
            editor.show_errors({{2, 0, "bad", false, "a.js"}});

            QVERIFY(!editor.rename_file("a.js", "b.js"));
            QVERIFY(!editor.rename_file("nope.js", "c.js"));

            QSignalSpy current(&editor, &ScriptEditor::current_file_changed);
            QVERIFY(editor.rename_file("a.js", "fx/a.js"));

            QCOMPARE(editor.files(), QStringList({"b.js", "fx/a.js"}));
            QCOMPARE(editor.current_file(), QString("fx/a.js"));
            QCOMPARE(current.size(), 1);
            QCOMPARE(editor.text(), QString("one\ntwo\nthree"));
            QCOMPARE(editor.saved_text(), QString("one\ntwo\n"));
            QVERIFY(editor.is_modified("fx/a.js"));
            QCOMPARE(editor.errors().first().file, QString("fx/a.js"));
            QCOMPARE(editor.text_edit()->extraSelections().size(), 1);
        }

        void remove_shows_another_file(){
            PlainScriptEditor editor;
            editor.set_files({{"a.js", "one"}, {"b.js", "two"}}, "a.js");
            type(editor, "!");
            QSignalSpy modified(&editor, &ScriptEditor::modified_changed);

            QVERIFY(editor.remove_file("a.js"));

            QCOMPARE(editor.files(), QStringList({"b.js"}));
            QCOMPARE(editor.current_file(), QString("b.js"));
            QCOMPARE(editor.text_edit()->toPlainText(), QString("two"));
            QVERIFY(editor.modified_files().isEmpty());
            QCOMPARE(modified.size(), 1);
            QCOMPARE(modified.at(0).at(0).toString(), QString("a.js"));

            // There's always one file.
            QVERIFY(!editor.remove_file("b.js"));
        }

        void errors_show_in_their_own_file(){
            PlainScriptEditor editor;
            editor.set_files({{"a.js", "one\ntwo\n"}, {"b.js", "one\ntwo\n"}}, "a.js");

            editor.show_errors({{2, 0, "bad", false, "b.js"}});
            QVERIFY(editor.text_edit()->extraSelections().isEmpty());

            editor.show_file("b.js");
            QCOMPARE(editor.text_edit()->extraSelections().size(), 1);
            QCOMPARE(editor.text_edit()->extraSelections().first().cursor.blockNumber(), 1);
        }

        void go_to_shows_the_file(){
            PlainScriptEditor editor;
            editor.set_files({{"a.js", "one"}, {"b.js", "one\ntwo\n"}}, "a.js");

            editor.go_to("b.js", 2, 3);

            QCOMPARE(editor.current_file(), QString("b.js"));
            QCOMPARE(editor.text_edit()->textCursor().blockNumber(), 1);
            QCOMPARE(editor.text_edit()->textCursor().positionInBlock(), 2);
        }
};

COSBY_TEST(TestScriptEditor)
#include "test_script_editor.moc"
