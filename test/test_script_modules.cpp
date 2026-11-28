#include "scripting/script_host.h"
#include "cosby_test.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

// Several script files: imports between them, unsaved texts, and errors
// that name the right file.
class TestScriptModules : public QObject {
    Q_OBJECT

    private:
        static void write(const QTemporaryDir& dir, const QString& file, const QByteArray& text){
            const QString path = dir.filePath(file);
            QDir().mkpath(QFileInfo(path).absolutePath());

            QFile out(path);
            QVERIFY(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
            out.write(text);
        }

        static script_sources sources(const QTemporaryDir& dir, const QHash<QString, QString>& texts = {}){
            script_sources s;
            s.folder = dir.path();
            s.texts = texts;
            return s;
        }

        // Messages name files relative to the scripts folder; the temporary
        // copy the run uses never shows.
        static bool leaks_a_path(const QString& message){
            return message.contains("file:") || message.contains(QDir::tempPath()) || message.contains("#module");
        }

    private slots:
        void files_import_each_other(){
            QTemporaryDir dir;
            write(dir, "main.js",
                  "import { star } from './fx/stars.js';\n"
                  "SceneApi.sprite('bg.png', {});\n"
                  "star(1);\n");
            write(dir, "fx/stars.js",
                  "export function star(x) {\n"
                  "    return SceneApi.sprite('star.png', { x: x });\n"
                  "}\n");

            script_host host;
            const auto error = host.evaluate(sources(dir));

            QVERIFY2(!error.has_value(), error ? qPrintable(error->message) : "");

            const auto& sprites = host.current_scene().sprites;
            QCOMPARE(sprites.size(), qsizetype(2));
            QCOMPARE(sprites[0].source, (source_location{"main.js", 2}));
            // In the helper, though `return SceneApi.sprite()` is a tail call.
            QCOMPARE(sprites[1].source, (source_location{"fx/stars.js", 2}));
            QCOMPARE(sprites[1].x, 1.0);
        }

        void samples_record_their_file(){
            QTemporaryDir dir;
            write(dir, "main.js", "import './sounds.js';\n");
            write(dir, "sounds.js", "\nSceneApi.sample(0, 'hit.wav', {});\n");

            script_host host;
            QVERIFY(!host.evaluate(sources(dir)).has_value());

            QCOMPARE(host.current_scene().samples.size(), qsizetype(1));
            QCOMPARE(host.current_scene().samples[0].source, (source_location{"sounds.js", 2}));
        }

        void unsaved_text_is_what_runs(){
            QTemporaryDir dir;
            write(dir, "main.js", "import { name } from './name.js';\nSceneApi.sprite(name, {});\n");
            write(dir, "name.js", "export const name = 'on-disk.png';\n");

            script_host host;
            QVERIFY(!host.evaluate(sources(dir, {{"name.js", "export const name = 'unsaved.png';\n"}})).has_value());

            QCOMPARE(host.current_scene().sprites[0].path, QString("unsaved.png"));

            // The files themselves are left alone.
            QFile on_disk(dir.filePath("name.js"));
            QVERIFY(on_disk.open(QIODevice::ReadOnly));
            QCOMPARE(on_disk.readAll(), QByteArray("export const name = 'on-disk.png';\n"));
        }

        void a_file_only_in_the_editor_can_be_imported(){
            QTemporaryDir dir;
            write(dir, "main.js", "import { name } from './fx/new.js';\nSceneApi.sprite(name, {});\n");

            script_host host;
            const auto error = host.evaluate(sources(dir, {{"fx/new.js", "export const name = 'new.png';\n"}}));

            QVERIFY2(!error.has_value(), error ? qPrintable(error->message) : "");
            QCOMPARE(host.current_scene().sprites[0].path, QString("new.png"));
        }

        void every_run_reads_the_files_again(){
            QTemporaryDir dir;
            write(dir, "main.js", "import { name } from './name.js';\nSceneApi.sprite(name, {});\n");
            write(dir, "name.js", "export const name = 'first.png';\n");

            script_host host;
            QVERIFY(!host.evaluate(sources(dir)).has_value());
            QCOMPARE(host.current_scene().sprites[0].path, QString("first.png"));

            // An engine caches modules by URL; a new run must not.
            write(dir, "name.js", "export const name = 'second.png';\n");
            QVERIFY(!host.evaluate(sources(dir)).has_value());
            QCOMPARE(host.current_scene().sprites.size(), qsizetype(1));
            QCOMPARE(host.current_scene().sprites[0].path, QString("second.png"));
        }

        void the_start_file_can_be_another_name(){
            QTemporaryDir dir;
            write(dir, "story.js", "SceneApi.sprite('a.png', {});\n");

            script_sources s = sources(dir);
            s.start_file = "story.js";

            script_host host;
            QVERIFY(!host.evaluate(s).has_value());
            QCOMPARE(host.current_scene().sprites[0].source, (source_location{"story.js", 1}));
        }

        void a_missing_start_file_is_an_error(){
            QTemporaryDir dir;

            script_host host;
            const auto error = host.evaluate(sources(dir));

            QVERIFY(error.has_value());
            QCOMPARE(error->message, QString("The start file main.js doesn't exist"));
        }

        void runtime_errors_name_their_file(){
            QTemporaryDir dir;
            write(dir, "main.js", "import { boom } from './fx/boom.js';\n\nboom();\n");
            write(dir, "fx/boom.js",
                  "export function boom() {\n"
                  "    const x = null;\n"
                  "    return x.y;\n"
                  "}\n");

            script_host host;
            const auto error = host.evaluate(sources(dir));

            QVERIFY(error.has_value());
            QVERIFY2(error->message.startsWith("TypeError"), qPrintable(error->message));
            QCOMPARE(error->where, (source_location{"fx/boom.js", 3}));
            QVERIFY2(!leaks_a_path(error->message), qPrintable(error->message));
        }

        void scene_api_errors_name_the_calling_file(){
            QTemporaryDir dir;
            write(dir, "main.js", "import './bad.js';\n");
            write(dir, "bad.js", "\nSceneApi.sprite('a.png', { layer: 'Nope' });\n");

            script_host host;
            const auto error = host.evaluate(sources(dir));

            QVERIFY(error.has_value());
            QCOMPARE(error->where, (source_location{"bad.js", 2}));
        }

        void thrown_values_are_errors_too(){
            QTemporaryDir dir;
            write(dir, "main.js", "import './a.js';\n");
            write(dir, "a.js", "throw 'stop here';\n");
            write(dir, "b.js", "throw { code: 1 };\n");

            script_host host;
            auto error = host.evaluate(sources(dir));

            QVERIFY(error.has_value());
            QCOMPARE(error->message, QString("stop here"));

            script_sources b = sources(dir);
            b.start_file = "b.js";
            QVERIFY(host.evaluate(b).has_value());
        }

        void syntax_errors_have_file_line_and_column(){
            QTemporaryDir dir;
            write(dir, "main.js", "import './fx/bad.js';\n");
            write(dir, "fx/bad.js", "let a = 1;\nlet = = 2;\n");

            script_host host;
            const auto error = host.evaluate(sources(dir));

            QVERIFY(error.has_value());
            QVERIFY2(error->message.startsWith("SyntaxError: "), qPrintable(error->message));
            QCOMPARE(error->where, (source_location{"fx/bad.js", 2}));
            QVERIFY(error->column > 0);
            QVERIFY2(!leaks_a_path(error->message), qPrintable(error->message));
        }

        void syntax_errors_in_the_start_file(){
            QTemporaryDir dir;
            write(dir, "main.js", "SceneApi.sprite('a.png', {});\n\nfunction (\n");

            script_host host;
            const auto error = host.evaluate(sources(dir));

            QVERIFY(error.has_value());
            QVERIFY2(error->message.startsWith("SyntaxError: "), qPrintable(error->message));
            QCOMPARE(error->where, (source_location{"main.js", 3}));
            QVERIFY2(!leaks_a_path(error->message), qPrintable(error->message));
        }

        void missing_files_suggest_a_name(){
            QTemporaryDir dir;
            write(dir, "main.js", "// stars\n\nimport { star } from './fx/star.js';\n");
            write(dir, "fx/stars.js", "export function star() {}\n");

            script_host host;
            const auto error = host.evaluate(sources(dir));

            QVERIFY(error.has_value());
            QVERIFY2(error->message.startsWith("Can't import \"fx/star.js\": there's no such file in the scripts folder."),
                     qPrintable(error->message));
            QVERIFY2(error->message.contains("fx/stars.js"), qPrintable(error->message));
            QCOMPARE(error->where, (source_location{"main.js", 3}));
        }

        void missing_files_in_an_imported_file(){
            QTemporaryDir dir;
            write(dir, "main.js", "import './fx/a.js';\n");
            write(dir, "fx/a.js", "\nimport './nope.js';\n");

            script_host host;
            const auto error = host.evaluate(sources(dir));

            QVERIFY(error.has_value());
            QVERIFY2(error->message.startsWith("Can't import \"fx/nope.js\""), qPrintable(error->message));
            QCOMPARE(error->where, (source_location{"fx/a.js", 2}));
        }

        // Qt reads "stars.js" like "./stars.js" (browsers would want the "./").
        void names_without_dot_slash_are_next_to_the_importer(){
            QTemporaryDir dir;
            write(dir, "main.js", "import { star } from 'fx/stars.js';\nstar();\n");
            write(dir, "fx/stars.js", "export function star() { SceneApi.sprite('a.png', {}); }\n");

            script_host host;
            const auto error = host.evaluate(sources(dir));

            QVERIFY2(!error.has_value(), error ? qPrintable(error->message) : "");
            QCOMPARE(host.current_scene().sprites.size(), qsizetype(1));
        }

        void missing_exports_are_errors(){
            QTemporaryDir dir;
            write(dir, "main.js", "import { nope } from './a.js';\n");
            write(dir, "a.js", "export const yes = 1;\n");

            script_host host;
            const auto error = host.evaluate(sources(dir));

            QVERIFY(error.has_value());
            QVERIFY2(error->message.contains("nope"), qPrintable(error->message));
            QCOMPARE(error->where.file, QString("main.js"));
        }

        void imports_must_stay_in_the_folder(){
            QTemporaryDir outer;
            write(outer, "secret.js", "export const x = 1;\n");
            write(outer, "scripts/main.js", "\nimport { x } from '../secret.js';\n");

            script_sources s;
            s.folder = outer.filePath("scripts");

            script_host host;
            const auto error = host.evaluate(s);

            QVERIFY(error.has_value());
            QCOMPARE(error->message, QString("Can't import \"../secret.js\": imports must stay inside the scripts folder"));
            QCOMPARE(error->where, (source_location{"main.js", 2}));
        }

        void undeclared_assignments_get_a_hint(){
            QTemporaryDir dir;
            write(dir, "main.js", "import './a.js';\n");
            write(dir, "a.js", "\ntotal = 10;\n");

            script_host host;
            const auto error = host.evaluate(sources(dir));

            QVERIFY(error.has_value());
            QCOMPARE(error->message, QString("ReferenceError: total is not defined. "
                                             "Scripts run in strict mode: declare it first with let, const or var"));
            QCOMPARE(error->where, (source_location{"a.js", 2}));
        }

        void other_undefined_names_get_no_hint(){
            QTemporaryDir dir;
            write(dir, "main.js", "let x = 1;\nx = totl + 1;\n");

            script_host host;
            const auto error = host.evaluate(sources(dir));

            QVERIFY(error.has_value());
            QCOMPARE(error->message, QString("ReferenceError: totl is not defined"));
        }

        void preload_errors_stay_in_the_preload(){
            QTemporaryDir dir;
            write(dir, "main.js", "SceneApi.sprite('a.png', {});\n");

            script_host host;
            const auto error = host.evaluate(sources(dir), "\nnope();\n");

            QVERIFY(error.has_value());
            QVERIFY(error->in_preload);
            QCOMPARE(error->where, (source_location{QString(), 2}));
        }

        void hidden_folders_are_not_copied(){
            QTemporaryDir dir;
            write(dir, "main.js", "import './.cache/x.js';\n");
            write(dir, ".cache/x.js", "SceneApi.sprite('a.png', {});\n");

            script_host host;
            const auto error = host.evaluate(sources(dir));

            QVERIFY(error.has_value());
            QVERIFY2(error->message.startsWith("Can't import \".cache/x.js\""), qPrintable(error->message));
        }
};

COSBY_TEST(TestScriptModules)
#include "test_script_modules.moc"
