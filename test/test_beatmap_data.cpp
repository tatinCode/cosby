#include "project/osu_parser.h"
#include "scripting/script_host.h"
#include "cosby_test.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

namespace {
    // A small map with a BPM change, a green line, kiai, a break, colours
    // and one of each kind of note.
    const char* const sample_osu =
        "osu file format v14\n"
        "\n"
        "[General]\n"
        "AudioFilename: audio.mp3\n"
        "PreviewTime: 4000\n"
        "Mode: 0\n"
        "\n"
        "[Editor]\n"
        "Bookmarks: 3000,1500\n"
        "\n"
        "[Metadata]\n"
        "Title:Song\n"
        "TitleUnicode:\xe6\x9b\xb2\n"
        "Artist:Someone\n"
        "Creator:mapper\n"
        "Version:Hard\n"
        "Tags:one two  three\n"
        "\n"
        "[Difficulty]\n"
        "HPDrainRate:6\n"
        "CircleSize:4\n"
        "OverallDifficulty:8\n"
        "SliderMultiplier:1.6\n"
        "SliderTickRate:2\n"
        "\n"
        "[Events]\n"
        "0,0,\"bg.jpg\",0,0\n"
        "2,5000,6000\n"
        "\n"
        "[TimingPoints]\n"
        "1000,500,4,2,1,60,1,0\n"
        "2000,-50,4,1,0,80,0,1\n"         // 2x, kiai on
        "4000,300,3,2,0,70,1,0\n"         // 200 BPM, kiai off
        "7000,-100,3,2,0,70,0,1\n"        // kiai to the end
        "\n"
        "[Colours]\n"
        "Combo2 : 0,0,255\n"
        "Combo1 : 255,0,0\n"
        "\n"
        "[HitObjects]\n"
        "100,100,1000,5,2,0:0:0:0:\n"                    // circle, new combo, whistle
        "200,100,1500,2,8,B|300:100,2,80\n"             // slider at 1x, 2 slides
        "300,100,2000,2,0,L|400:100,1,160\n"            // slider at 2x
        "256,192,3000,12,0,3800,0:0:0:0:\n"             // spinner
        "50,60,4500,1,4,0:0:0:0:\n"                     // after the spinner: new combo, finish
        "70,80,8000,37,0,0:0:0:0:\n";                   // new combo skipping 2 colours

    QString write_file(const QTemporaryDir& dir, const QByteArray& text){
        const QString path = dir.filePath("map.osu");
        QFile file(path);

        if(file.open(QIODevice::WriteOnly)){
            file.write(text);
        }

        return path;
    }

    beatmap_data parse(const QTemporaryDir& dir, const QByteArray& text){
        return parse_beatmap_metadata(write_file(dir, text)).beatmap;
    }
}

// Everything parse_beatmap_metadata() reads for scripts.
class TestBeatmapData : public QObject {
    Q_OBJECT

    private slots:
        void reads_metadata_and_difficulty(){
            QTemporaryDir dir;
            const beatmap_data data = parse(dir, sample_osu);

            QCOMPARE(data.title, QString("Song"));
            QCOMPARE(data.title_unicode, QString::fromUtf8("\xe6\x9b\xb2"));
            QCOMPARE(data.artist, QString("Someone"));
            QCOMPARE(data.creator, QString("mapper"));
            QCOMPARE(data.version, QString("Hard"));
            QCOMPARE(data.tags, QStringList({"one", "two", "three"}));
            QCOMPARE(data.preview_time, 4000.0);
            QCOMPARE(data.hp, 6.0);
            QCOMPARE(data.cs, 4.0);
            QCOMPARE(data.od, 8.0);
            QCOMPARE(data.ar, 8.0);         // OD, as the file has no AR
            QCOMPARE(data.slider_multiplier, 1.6);
            QCOMPARE(data.slider_tick_rate, 2.0);
            QCOMPARE(data.bookmarks, QList<double>({1500, 3000}));
        }

        void reads_timing_points_with_their_red_lines_values(){
            QTemporaryDir dir;
            const beatmap_data data = parse(dir, sample_osu);

            QCOMPARE(data.timing_points.size(), qsizetype(4));

            const timing_point& green = data.timing_points.at(1);
            QVERIFY(!green.uninherited);
            QCOMPARE(green.beat_length, 500.0);
            QCOMPARE(green.slider_velocity, 2.0);
            QCOMPARE(green.sample_set, 1);
            QCOMPARE(green.volume, 80);
            QVERIFY(green.kiai);

            const timing_point& red = data.timing_points.at(2);
            QVERIFY(red.uninherited);
            QCOMPARE(red.beat_length, 300.0);
            QCOMPARE(red.meter, 3);
            QCOMPARE(data.timing_points.at(3).meter, 3);

            const beat_grid grid = data.grid();
            QCOMPARE(grid.sections().size(), qsizetype(2));
            QCOMPARE(grid.bpm_at(4500), 200.0);
        }

        void works_out_kiai_and_reads_breaks(){
            QTemporaryDir dir;
            const beatmap_data data = parse(dir, sample_osu);

            QCOMPARE(data.kiai.size(), qsizetype(2));
            QCOMPARE(data.kiai.at(0).start, 2000.0);
            QCOMPARE(data.kiai.at(0).end, 4000.0);
            QCOMPARE(data.kiai.at(1).start, 7000.0);
            QCOMPARE(data.kiai.at(1).end, 8000.0);      // ends with the last note

            QCOMPARE(data.breaks.size(), qsizetype(1));
            QCOMPARE(data.breaks.at(0).start, 5000.0);
            QCOMPARE(data.breaks.at(0).end, 6000.0);
        }

        void reads_each_kind_of_note(){
            QTemporaryDir dir;
            const beatmap_data data = parse(dir, sample_osu);
            const QList<hit_object>& h = data.hit_objects;

            QCOMPARE(h.size(), qsizetype(6));

            QCOMPARE(h.at(0).kind, hit_object_kind::circle);
            QCOMPARE(h.at(0).end_time, 1000.0);
            QCOMPARE(h.at(0).hit_sound, 2);

            // 1.6 * 100 px per beat at 1x: 80 px is half a beat (250 ms), twice.
            QCOMPARE(h.at(1).kind, hit_object_kind::slider);
            QCOMPARE(h.at(1).slides, 2);
            QCOMPARE(h.at(1).length, 80.0);
            QCOMPARE(h.at(1).end_time, 2000.0);
            QCOMPARE(h.at(1).hit_sound, 8);

            // At 2x, 160 px is half a beat.
            QCOMPARE(h.at(2).end_time, 2250.0);

            QCOMPARE(h.at(3).kind, hit_object_kind::spinner);
            QCOMPARE(h.at(3).end_time, 3800.0);

            QCOMPARE(h.at(4).x, 50.0);
            QCOMPARE(h.at(4).y, 60.0);
        }

        void numbers_combos_as_osu_does(){
            QTemporaryDir dir;
            const beatmap_data data = parse(dir, sample_osu);
            const QList<hit_object>& h = data.hit_objects;

            const QList<QColor> colors{QColor(255, 0, 0), QColor(0, 0, 255)};
            QCOMPARE(data.combo_colors, colors);

            // circle, slider, slider: combo 0, numbered 1-3
            QVERIFY(h.at(0).new_combo);
            QCOMPARE(h.at(2).combo, 0);
            QCOMPARE(h.at(2).combo_number, 3);
            QCOMPARE(h.at(2).combo_color, colors.at(0));

            // spinners and the note after one start combos
            QVERIFY(h.at(3).new_combo);
            QCOMPARE(h.at(3).combo, 1);
            QVERIFY(h.at(4).new_combo);
            QCOMPARE(h.at(4).combo, 2);
            QCOMPARE(h.at(4).combo_number, 1);
            QCOMPARE(h.at(4).combo_color, colors.at(0));    // the third colour of two

            // type 37 = new combo (4) + skip 2 (32) + circle (1): colour 2 + 1 + 2
            QVERIFY(h.at(5).new_combo);
            QCOMPARE(h.at(5).combo, 3);
            QCOMPARE(h.at(5).combo_color, colors.at(1));    // colour 5 of two
        }

        void uses_default_colours_and_grid_without_them(){
            QTemporaryDir dir;
            const beatmap_data data = parse(dir, "osu file format v14\n\n[HitObjects]\n1,2,300,1,0\n");

            QCOMPARE(data.combo_colors, default_combo_colors());
            QCOMPARE(data.hit_objects.at(0).combo_color, default_combo_colors().at(0));
            QCOMPARE(data.grid(), beat_grid());
            QVERIFY(data.kiai.isEmpty());
        }

        void skips_lines_it_cannot_read(){
            QTemporaryDir dir;
            const beatmap_data data = parse(dir,
                    "[TimingPoints]\n"
                    "nonsense\n"
                    "500,abc,4,2,0,100,1,0\n"
                    "600,400,4,2,0,100,1,0\n"
                    "[HitObjects]\n"
                    "1,2\n"
                    "x,2,300,1,0\n"
                    "1,2,300,1,0\n");

            QCOMPARE(data.timing_points.size(), qsizetype(1));
            QCOMPARE(data.hit_objects.size(), qsizetype(1));
        }

        void old_files_without_the_red_line_flag_still_work(){
            QTemporaryDir dir;
            const beatmap_data data = parse(dir, "[TimingPoints]\n1000,500\n2000,-200\n");

            QCOMPARE(data.timing_points.size(), qsizetype(2));
            QVERIFY(data.timing_points.at(0).uninherited);
            QVERIFY(!data.timing_points.at(1).uninherited);
            QCOMPARE(data.timing_points.at(1).slider_velocity, 0.5);
        }
};

COSBY_TEST(TestBeatmapData)

namespace {
    // The value of `expression` in a script, as JSON, run with `data`.
    QString run(const beatmap_data& data, const QString& expression, QString* error = nullptr){
        script_host host;
        QString printed;
        QObject::connect(&host, &script_host::output, [&](const QString& text){ printed += text; });

        script_sources sources;
        sources.texts.insert(sources.start_file, QStringLiteral("print(JSON.stringify(%1));").arg(expression));
        sources.beatmap = data;

        const auto problem = host.evaluate(sources);

        if(error){
            *error = problem ? problem->message : QString();
        }

        return printed;
    }
}

// The global `Beatmap` scripts see.
class TestScriptBeatmap : public QObject {
    Q_OBJECT

    private:
        beatmap_data sample(){
            return parse(m_dir, sample_osu);
        }

        QTemporaryDir m_dir;

    private slots:
        void has_the_beatmaps_values(){
            const beatmap_data data = sample();

            QCOMPARE(run(data, "[Beatmap.title, Beatmap.version, Beatmap.mode, Beatmap.difficulty.od]"),
                    QString(R"(["Song","Hard","osu",8])"));
            QCOMPARE(run(data, "Beatmap.bookmarks"), QString("[1500,3000]"));
            QCOMPARE(run(data, "Beatmap.kiai[0]"), QString(R"({"startTime":2000,"endTime":4000})"));
            QCOMPARE(run(data, "Beatmap.comboColors"), QString("[[255,0,0],[0,0,255]]"));
            QCOMPARE(run(data, "Beatmap.timingPoints[1]"),
                    QString(R"({"time":2000,"uninherited":false,"beatLength":500,"bpm":120,"meter":4,)"
                            R"("sliderVelocity":2,"sampleSet":"Normal","sampleIndex":0,"volume":80,"kiai":true})"));
        }

        void has_the_notes(){
            const beatmap_data data = sample();

            QCOMPARE(run(data, "Beatmap.hitObjects.length"), QString("6"));
            QCOMPARE(run(data, "Beatmap.hitObjects[1]"),
                    QString(R"({"time":1500,"endTime":2000,"x":200,"y":100,"kind":"slider","newCombo":false,)"
                            R"("combo":0,"comboNumber":2,"comboColor":[255,0,0],)"
                            R"("hitSound":{"whistle":false,"finish":false,"clap":true},"slides":2,"length":80})"));
            QCOMPARE(run(data, "'slides' in Beatmap.hitObjects[0]"), QString("false"));
        }

        void is_read_only(){
            QString error;
            run(sample(), "Beatmap.hitObjects[0].time = 5", &error);

            QVERIFY2(error.contains("TypeError"), qPrintable(error));

            run(sample(), "Beatmap.title = 'other'", &error);
            QVERIFY2(error.contains("TypeError"), qPrintable(error));

            run(sample(), "Beatmap.snap = null", &error);
            QVERIFY2(error.contains("TypeError"), qPrintable(error));
        }

        void helpers_follow_bpm_changes(){
            const beatmap_data data = sample();

            QCOMPARE(run(data, "[Beatmap.bpmAt(0), Beatmap.bpmAt(4000), Beatmap.beatLengthAt(5000)]"),
                    QString("[120,200,300]"));
            QCOMPARE(run(data, "[Beatmap.snap(1240), Beatmap.snap(1130, 4), Beatmap.snap(3900)]"),
                    QString("[1000,1125,4000]"));
            QCOMPARE(run(data, "Beatmap.beats(3000, 4700)"), QString("[3000,3500,4000,4300,4600]"));
            QCOMPARE(run(data, "Beatmap.beats(4000, 4300, 2)"), QString("[4000,4150]"));
        }

        void bpm_has_no_float_noise(){
            beatmap_data data;
            timing_point point;
            point.beat_length = 447.761194029851;   // 134 BPM, as osu! writes it
            data.timing_points.append(point);

            QCOMPARE(run(data, "[Beatmap.bpmAt(0), Beatmap.timingPoints[0].bpm]"), QString("[134,134]"));
        }

        void snapped_times_are_whole_ms(){
            beatmap_data data;
            data.timing_points.append(timing_point{});     // 180 BPM from 0

            QCOMPARE(run(data, "[Beatmap.snap(340), Beatmap.beats(0, 1000)]"), QString("[333,[0,333,667]]"));
        }

        void without_a_project_it_is_empty_at_180_bpm(){
            QCOMPARE(run(beatmap_data(), "[Beatmap.hitObjects.length, Beatmap.bpmAt(0), Beatmap.title]"),
                    QString(R"([0,180,""])"));
            QCOMPARE(run(beatmap_data(), "Beatmap.comboColors.length"), QString("4"));
        }

        void wrong_arguments_say_what_is_wrong(){
            QString error;

            run(beatmap_data(), "Beatmap.snap('soon')", &error);
            QCOMPARE(error, QString("TypeError: Beatmap.snap(time, divisor): time must be a number (got \"soon\")"));

            run(beatmap_data(), "Beatmap.beats(0, 1000, 0)", &error);
            QVERIFY2(error.startsWith("TypeError: Beatmap.beats(startTime, endTime, divisor): divisor must be a whole number from 1 to 64"),
                    qPrintable(error));

            run(beatmap_data(), "Beatmap.snap(0, 1.5)", &error);
            QVERIFY2(error.contains("divisor must be a whole number"), qPrintable(error));

            run(beatmap_data(), "Beatmap.beats(0, Infinity)", &error);
            QVERIFY2(error.contains("endTime must be a number"), qPrintable(error));

            run(beatmap_data(), "Beatmap.beats(0, 1e12)", &error);
            QVERIFY2(error.contains("is the range right?"), qPrintable(error));

            run(beatmap_data(), "Beatmap.bpmAt()", &error);
            QVERIFY2(error.contains("time must be a number (got undefined)"), qPrintable(error));
        }

        void errors_point_at_the_calling_line(){
            script_host host;
            script_sources sources;
            sources.texts.insert(sources.start_file, QStringLiteral(
                    "function at(t) {\n"
                    "    return Beatmap.snap(t, 0);\n"
                    "}\n"
                    "at(5);\n"));

            const auto error = host.evaluate(sources);

            QVERIFY(error.has_value());
            QCOMPARE(error->where.file, QString("main.js"));
            QCOMPARE(error->where.line, 2);
        }
};

COSBY_TEST(TestScriptBeatmap)

#include "test_beatmap_data.moc"
