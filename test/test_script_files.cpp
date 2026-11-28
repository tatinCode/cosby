#include "scripting/script_files.h"
#include "cosby_test.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

class TestScriptFiles : public QObject {
    Q_OBJECT

    private:
        static void touch(const QTemporaryDir& dir, const QString& file){
            const QString path = dir.filePath(file);
            QDir().mkpath(QFileInfo(path).absolutePath());

            QFile out(path);
            QVERIFY(out.open(QIODevice::WriteOnly));
        }

        static QString name(const QString& input, const QStringList& existing = {}){
            return script_file_name(input, existing);
        }

        static QString problem(const QString& input, const QStringList& existing = {}){
            QString error;
            const QString file = script_file_name(input, existing, &error);

            return file.isEmpty() ? error : QString();
        }

    private slots:
        void lists_scripts_in_subfolders(){
            QTemporaryDir dir;
            touch(dir, "main.js");
            touch(dir, "Zoom.mjs");
            touch(dir, "fx/stars.js");
            touch(dir, "fx/deep/x.JS");
            touch(dir, "notes.txt");
            touch(dir, ".hidden.js");
            touch(dir, ".cache/x.js");

            QCOMPARE(list_script_files(dir.path()),
                     QStringList({"fx/deep/x.JS", "fx/stars.js", "main.js", "Zoom.mjs"}));
        }

        void lists_nothing_without_a_folder(){
            QVERIFY(list_script_files(QString()).isEmpty());
            QVERIFY(list_script_files("/no/such/folder/anywhere").isEmpty());
        }

        void sorts_ignoring_case(){
            QStringList files{"zoom.js", "Main.js", "fx/a.js", "main.js"};
            sort_script_files(files);

            QCOMPARE(files, QStringList({"fx/a.js", "Main.js", "main.js", "zoom.js"}));
        }

        void names_get_a_js_extension(){
            QCOMPARE(name("stars"), QString("stars.js"));
            QCOMPARE(name("stars.js"), QString("stars.js"));
            QCOMPARE(name("stars.mjs"), QString("stars.mjs"));
            QCOMPARE(name("stars.v2"), QString("stars.v2.js"));
            QCOMPARE(name("  stars  "), QString("stars.js"));
        }

        void names_can_have_folders(){
            QCOMPARE(name("fx/stars"), QString("fx/stars.js"));
            QCOMPARE(name("fx\\stars.js"), QString("fx/stars.js"));
            QCOMPARE(name("./fx//stars.js"), QString("fx/stars.js"));
            QCOMPARE(name("fx/../stars.js"), QString("stars.js"));
        }

        void names_stay_in_the_folder(){
            QVERIFY(!problem("../stars.js").isEmpty());
            QVERIFY(!problem("fx/../../stars.js").isEmpty());
            QVERIFY(!problem("/tmp/stars.js").isEmpty());
            QVERIFY(!problem("C:/stars.js").isEmpty());
            QVERIFY(!problem("..").isEmpty());
        }

        void bad_names_say_why(){
            QCOMPARE(problem(""), QString("Type a name for the file"));
            QCOMPARE(problem("   "), QString("Type a name for the file"));
            QCOMPARE(problem(".stars.js"), QString("Names can't start with a dot (\".stars.js\")"));
            QCOMPARE(problem("fx/.cache/a.js"), QString("Names can't start with a dot (\".cache\")"));
            QCOMPARE(problem("a?.js"), QString("Names can't contain \"?\""));
            QCOMPARE(problem("a:b.js"), QString("Names can't contain \":\""));
            QCOMPARE(problem(QString("a") + QChar(9) + "b"), QString("Names can't contain control characters"));
            QCOMPARE(problem("fx /a.js"), QString("Names can't end with a space (\"fx \")"));
        }

        void taken_names_are_refused_whatever_the_case(){
            const QStringList existing{"main.js", "fx/stars.js"};

            QCOMPARE(problem("fx/stars", existing), QString("fx/stars.js already exists"));
            QCOMPARE(problem("FX/Stars.js", existing), QString("fx/stars.js already exists"));
            QCOMPARE(name("fx/moon", existing), QString("fx/moon.js"));
        }
};

COSBY_TEST(TestScriptFiles)
#include "test_script_files.moc"
