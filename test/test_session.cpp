#include "project/session.h"
#include "cosby_test.h"

#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

class TestSession : public QObject {
    Q_OBJECT

    private:
        QTemporaryDir m_dir;

        QString settings_file() const{
            return m_dir.filePath("settings.ini");
        }

    private slots:
        void init(){
            QFile::remove(settings_file());
        }

        void the_last_project_comes_back_once(){
            {
                QSettings settings(settings_file(), QSettings::IniFormat);
                remember_last_project(settings, "/songs/a/project.cosby");
            }

            QSettings settings(settings_file(), QSettings::IniFormat);
            QCOMPARE(take_last_project(settings), QString("/songs/a/project.cosby"));

            // Taken: if it fails to open, the next start is empty.
            QCOMPARE(take_last_project(settings), QString());
        }

        void no_project_remembers_nothing(){
            QSettings settings(settings_file(), QSettings::IniFormat);
            remember_last_project(settings, "/songs/a/project.cosby");
            remember_last_project(settings, QString());

            QCOMPARE(take_last_project(settings), QString());
        }

        void tabs_are_kept_per_project(){
            QSettings settings(settings_file(), QSettings::IniFormat);
            const QStringList recent{"/songs/a/project.cosby", "/songs/b/project.cosby"};

            save_script_tabs(settings, recent.at(0), {{"main.js", "fx/stars.js"}, "fx/stars.js"}, recent);
            save_script_tabs(settings, recent.at(1), {{"b.js"}, "b.js"}, recent);

            const script_tabs a = load_script_tabs(settings, recent.at(0));
            QCOMPARE(a.files, QStringList({"main.js", "fx/stars.js"}));
            QCOMPARE(a.current, QString("fx/stars.js"));
            QCOMPARE(load_script_tabs(settings, recent.at(1)).files, QStringList({"b.js"}));

            QVERIFY(load_script_tabs(settings, "/songs/new/project.cosby").files.isEmpty());
        }

        void tabs_of_forgotten_projects_go(){
            QSettings settings(settings_file(), QSettings::IniFormat);

            save_script_tabs(settings, "/songs/old/project.cosby", {{"old.js"}, "old.js"}, {});
            save_script_tabs(settings, "/songs/a/project.cosby", {{"a.js"}, "a.js"}, {"/songs/a/project.cosby"});

            QVERIFY(load_script_tabs(settings, "/songs/old/project.cosby").files.isEmpty());
            QCOMPARE(load_script_tabs(settings, "/songs/a/project.cosby").files, QStringList({"a.js"}));
        }
};

COSBY_TEST(TestSession)
#include "test_session.moc"
