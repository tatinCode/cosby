#include "timeline_view.h"
#include "ui/timeline_model.h"
#include "ui/beat_snap.h"
#include "core/time_format.h"
#include "cosby_test.h"

#include <QAction>
#include <QClipboard>
#include <QGuiApplication>
#include <QHelpEvent>
#include <QLineEdit>
#include <QSignalSpy>
#include <QToolTip>
#include <QtTest>

#include <climits>

// The timeline: its row model, the widget, and the time box's parsing.

namespace {
    command make_command(cmd_t type, int t0, int t1){
        command cmd;
        cmd.type = type;
        cmd.t0 = t0;
        cmd.t1 = t1;
        return cmd;
    }

    qsizetype add(scene& sc, const QString& path, layer_t layer, int line,
            QVector<command> cmds = {}, const QString& name = QString()){
        const qsizetype index = sc.add_sprite(path, layer, origin_t::center, 320, 240);
        sc.sprites[index].source.line = line;
        sc.sprites[index].name = name;
        sc.sprites[index].cmds = std::move(cmds);
        return index;
    }

    QStringList labels(const timeline_model& model){
        QStringList out;
        for(const timeline_row& row : model.rows()){
            out << QString(row.depth * 2, ' ') + row.label;
        }
        return out;
    }

    int find_row(const timeline_model& model, const QString& label){
        const auto& rows = model.rows();
        for(int i = 0; i < rows.size(); ++i){
            if(rows.at(i).label == label){
                return i;
            }
        }
        return -1;
    }
}

class TestTimelineModel : public QObject {
    Q_OBJECT

    private slots:
        void empty_scene_has_no_rows(){
            timeline_model model;
            model.set_scene(scene{});

            QVERIFY(model.rows().isEmpty());
            QVERIFY(model.is_empty());
            QVERIFY(model.time_begin() > model.time_end());
        }

        void layers_follow_osu_draw_order(){
            scene sc;
            add(sc, "over.png", layer_t::overlay, 1);
            add(sc, "front.png", layer_t::foreground, 2);
            add(sc, "bg.jpg", layer_t::background, 3);

            timeline_model model;
            model.set_scene(sc);

            QCOMPARE(labels(model), (QStringList{
                "Background", "  bg.jpg",
                "Foreground", "  front.png",
                "Overlay", "  over.png"}));
            QCOMPARE(model.rows().first().detail, QString("1 sprite"));
        }

        void same_call_site_is_grouped(){
            scene sc;
            add(sc, "bg.jpg", layer_t::background, 1);
            for(int i = 0; i < 3; ++i){
                add(sc, "sb/star.png", layer_t::foreground, 5, {make_command(cmd_t::fade, i * 100, i * 100 + 50)});
            }

            timeline_model model;
            model.set_scene(sc);

            QCOMPARE(labels(model), (QStringList{
                "Background", "  bg.jpg",
                "Foreground", "  star.png ×3"}));

            const timeline_row& group = model.rows().at(3);
            QCOMPARE(group.kind, timeline_row_kind::group);
            QCOMPARE(group.sprite_count, qsizetype(3));
            QCOMPARE(group.source.line, 5);
            QCOMPARE(group.detail, QString("line 5"));
            QVERIFY(group.expandable);
            QVERIFY(!group.expanded);   // collapsed by default
            QCOMPARE(group.bars.size(), qsizetype(3));  // no overlap: three spans
        }

        void different_names_or_files_split_groups(){
            scene sc;
            add(sc, "a.png", layer_t::foreground, 5, {}, "left");
            add(sc, "a.png", layer_t::foreground, 5, {}, "right");
            add(sc, "b.png", layer_t::foreground, 5);

            timeline_model model;
            model.set_scene(sc);

            QCOMPARE(labels(model), (QStringList{"Foreground", "  left", "  right", "  b.png"}));
        }

        void unknown_line_is_never_grouped(){
            scene sc;
            add(sc, "a.png", layer_t::foreground, 0);
            add(sc, "a.png", layer_t::foreground, 0);

            timeline_model model;
            model.set_scene(sc);

            QCOMPARE(labels(model), (QStringList{"Foreground", "  a.png", "  a.png"}));
            QVERIFY(model.rows().at(1).key != model.rows().at(2).key);
            QCOMPARE(model.rows().at(1).detail, QString());
        }

        void groups_keep_first_appearance_order(){
            scene sc;
            add(sc, "a.png", layer_t::foreground, 1);
            add(sc, "b.png", layer_t::foreground, 2);
            add(sc, "a.png", layer_t::foreground, 1);

            timeline_model model;
            model.set_scene(sc);

            QCOMPARE(labels(model), (QStringList{"Foreground", "  a.png ×2", "  b.png"}));
        }

        void group_lifetimes_are_merged(){
            scene sc;
            add(sc, "p.png", layer_t::foreground, 3, {make_command(cmd_t::fade, 0, 100)});
            add(sc, "p.png", layer_t::foreground, 3, {make_command(cmd_t::fade, 50, 200)});
            add(sc, "p.png", layer_t::foreground, 3, {make_command(cmd_t::move, 300, 400)});
            add(sc, "p.png", layer_t::foreground, 3);  // no commands: no bar

            timeline_model model;
            model.set_scene(sc);

            const auto& bars = model.rows().at(1).bars;
            QCOMPARE(bars.size(), qsizetype(2));
            QCOMPARE(bars.at(0).t0, 0);
            QCOMPARE(bars.at(0).t1, 200);
            QCOMPARE(bars.at(1).t0, 300);
            QCOMPARE(bars.at(1).t1, 400);
            QVERIFY(!bars.at(0).is_command());
        }

        void expanding_shows_members_and_command_lanes(){
            scene sc;
            add(sc, "p.png", layer_t::foreground, 3, {
                    make_command(cmd_t::scale, 0, 100),
                    make_command(cmd_t::fade, 0, 50),
                    make_command(cmd_t::fade, 500, 600)});
            add(sc, "p.png", layer_t::foreground, 3, {make_command(cmd_t::move, 0, 10)});

            timeline_model model;
            model.set_scene(sc);

            model.toggle_expanded(find_row(model, "p.png ×2"));
            QCOMPARE(labels(model), (QStringList{"Foreground", "  p.png ×2", "    p.png", "    p.png"}));

            model.toggle_expanded(2);
            // Lanes in enum order (fade before scale), one per type used.
            QCOMPARE(labels(model), (QStringList{
                "Foreground", "  p.png ×2",
                "    p.png", "      Fade", "      Scale",
                "    p.png"}));

            const timeline_row& fade = model.rows().at(3);
            QCOMPARE(fade.kind, timeline_row_kind::command_lane);
            QCOMPARE(fade.command_type, cmd_t::fade);
            QCOMPARE(fade.bars.size(), qsizetype(2));
            QVERIFY(fade.bars.at(0).is_command());
            QCOMPARE(fade.bars.at(1).command, qsizetype(2));
            QCOMPARE(fade.bars.at(1).sprite, qsizetype(0));
        }

        void collapsing_a_layer_hides_its_sprites(){
            scene sc;
            add(sc, "bg.jpg", layer_t::background, 1);
            add(sc, "front.png", layer_t::foreground, 2);

            timeline_model model;
            model.set_scene(sc);
            model.toggle_expanded(0);

            QCOMPARE(labels(model), (QStringList{"Background", "Foreground", "  front.png"}));
            QVERIFY(!model.rows().at(0).expanded);
        }

        void expand_state_survives_a_rerun(){
            auto build = []{
                scene sc;
                add(sc, "p.png", layer_t::foreground, 3, {make_command(cmd_t::fade, 0, 1)});
                add(sc, "p.png", layer_t::foreground, 3, {make_command(cmd_t::fade, 0, 1)});
                return sc;
            };

            timeline_model model;
            model.set_scene(build());
            model.toggle_expanded(1);
            model.toggle_expanded(2);   // first member
            const QStringList before = labels(model);

            // A new run: a different scene object with the same content.
            model.set_scene(build());

            QCOMPARE(labels(model), before);
            QVERIFY(model.rows().at(1).expanded);
            QVERIFY(model.rows().at(2).expanded);
        }

        void sprites_without_commands_cannot_expand(){
            scene sc;
            add(sc, "a.png", layer_t::foreground, 1);

            timeline_model model;
            model.set_scene(sc);
            model.toggle_expanded(1);

            QVERIFY(!model.rows().at(1).expandable);
            QCOMPARE(model.rows().size(), qsizetype(2));
            QVERIFY(model.rows().at(1).bars.isEmpty());
        }

        void time_range_covers_all_commands(){
            scene sc;
            add(sc, "a.png", layer_t::foreground, 1, {make_command(cmd_t::fade, 500, 900)});
            // An instant / "from t0 on" flag counts as its start time.
            add(sc, "b.png", layer_t::overlay, 2, {make_command(cmd_t::flip_h, 2000, 0)});
            add(sc, "c.png", layer_t::background, 3, {make_command(cmd_t::move, -1000, 100)});

            timeline_model model;
            model.set_scene(sc);

            QCOMPARE(model.time_begin(), -1000);
            QCOMPARE(model.time_end(), 2000);
        }

        void model_keeps_its_own_copy(){
            scene sc;
            add(sc, "a.png", layer_t::foreground, 1, {make_command(cmd_t::fade, 0, 100)});

            timeline_model model;
            model.set_scene(sc);

            // The script host resets its scene on the next run.
            sc = scene{};

            QCOMPARE(model.current_scene().sprites.size(), qsizetype(1));
            QCOMPARE(model.current_scene().sprites.first().cmds.size(), qsizetype(1));
        }

        void named_sprite_uses_its_name(){
            scene sc;
            add(sc, "sb/very/long/path/flash.png", layer_t::foreground, 1, {}, "beat flash");

            timeline_model model;
            model.set_scene(sc);

            QCOMPARE(model.rows().at(1).label, QString("beat flash"));
        }

        void loops_and_triggers_get_their_own_lanes(){
            scene sc;
            const qsizetype i = add(sc, "a.png", layer_t::foreground, 3, {make_command(cmd_t::fade, 0, 100)});

            loop_group loop;
            loop.start = 1000;
            loop.count = 3;
            loop.cmds << make_command(cmd_t::scale, 100, 300);
            sc.sprites[i].loops << loop << loop_group{};    // the second is empty

            trigger_group trigger;
            trigger.trigger = "HitSoundClap";
            trigger.start = 500;
            trigger.end = 9000;
            trigger.cmds << make_command(cmd_t::fade, 0, 50);
            sc.sprites[i].triggers << trigger;

            timeline_model model;
            model.set_scene(sc);
            model.set_expanded(model.rows().at(1).key, true);

            QCOMPARE(labels(model), (QStringList{"Foreground", "  a.png", "    Fade", "    Loops", "    Triggers"}));

            // Lifetime: up to the end of the third pass (1100 + 3 * 200).
            QCOMPARE(model.rows().at(1).bars.first().t1, 1700);

            const timeline_row& loops = model.rows().at(3);
            QCOMPARE(loops.kind, timeline_row_kind::loop_lane);
            QCOMPARE(loops.bars.size(), qsizetype(2));
            QCOMPARE(loops.bars[0].kind, timeline_bar_kind::loop);
            QCOMPARE(loops.bars[0].t0, 1100);
            QCOMPARE(loops.bars[0].t1, 1700);
            QCOMPARE(loops.bars[0].command, qsizetype(0));
            QCOMPARE(loops.bars[1].t0, 0);               // empty: a marker at its start
            QCOMPARE(loops.bars[1].t1, 0);

            const timeline_row& triggers = model.rows().at(4);
            QCOMPARE(triggers.kind, timeline_row_kind::trigger_lane);
            QCOMPARE(triggers.bars.first().kind, timeline_bar_kind::trigger);
            QCOMPARE(triggers.bars.first().t1, 9000);

            // Triggers aren't part of the lifetime, but the timeline covers them.
            QCOMPARE(model.time_begin(), 0);
            QCOMPARE(model.time_end(), 9000);
        }

        void a_sprite_with_only_a_loop_can_expand(){
            scene sc;
            const qsizetype i = add(sc, "a.png", layer_t::foreground, 1);
            loop_group loop;
            loop.cmds << make_command(cmd_t::fade, 0, 10);
            sc.sprites[i].loops << loop;

            timeline_model model;
            model.set_scene(sc);
            QVERIFY(model.rows().at(1).expandable);
        }

        void samples_have_a_row_of_their_own(){
            scene sc;
            add(sc, "a.png", layer_t::foreground, 1, {make_command(cmd_t::fade, 0, 100)});
            sc.samples << sample{2500, layer_t::foreground, "hit.wav", 100, {QString(), 4}}
                       << sample{50, layer_t::pass, "pass.wav", 60, {QString(), 5}};

            timeline_model model;
            model.set_scene(sc);

            QCOMPARE(labels(model), (QStringList{"Foreground", "  a.png", "Samples"}));

            const timeline_row& row = model.rows().last();
            QCOMPARE(row.kind, timeline_row_kind::samples);
            QCOMPARE(row.detail, QString("2 sounds"));
            QCOMPARE(row.bars.size(), qsizetype(2));
            QCOMPARE(row.bars[0].kind, timeline_bar_kind::sample);
            QCOMPARE(row.bars[0].t0, 2500);
            QCOMPARE(row.bars[1].command, qsizetype(1));

            QCOMPARE(model.time_end(), 2500);
        }

        void only_samples_is_not_empty(){
            scene sc;
            sc.samples << sample{100, layer_t::foreground, "hit.wav", 100, {QString(), 1}};

            timeline_model model;
            model.set_scene(sc);

            QVERIFY(!model.is_empty());
            QCOMPARE(labels(model), QStringList{"Samples"});
            QCOMPARE(model.time_begin(), 100);
            QCOMPARE(model.time_end(), 100);
        }

        void labels_with_percent_signs_are_literal(){
            scene sc;
            add(sc, "100%25%2.png", layer_t::foreground, 1);
            add(sc, "100%25%2.png", layer_t::foreground, 1);

            timeline_model model;
            model.set_scene(sc);

            QCOMPARE(model.rows().at(1).label, QString("100%25%2.png ×2"));
        }
};

COSBY_TEST(TestTimelineModel)

class TestTimeFormat : public QObject {
    Q_OBJECT

    private slots:
        void formats_osu_timestamps(){
            QCOMPARE(format_osu_timestamp(0), QString("00:00:000"));
            QCOMPARE(format_osu_timestamp(83456), QString("01:23:456"));
            QCOMPARE(format_osu_timestamp(7), QString("00:00:007"));
            QCOMPARE(format_osu_timestamp(61 * 60000 + 5), QString("61:00:005"));
            QCOMPARE(format_osu_timestamp(-250), QString("-00:00:250"));
        }

        void parses_accepted_formats_data(){
            QTest::addColumn<QString>("input");
            QTest::addColumn<qint64>("current");
            QTest::addColumn<qint64>("expected");

            QTest::newRow("ms") << "83456" << qint64(0) << qint64(83456);
            QTest::newRow("ms, spaces") << "  83456 " << qint64(0) << qint64(83456);
            QTest::newRow("zero") << "0" << qint64(5000) << qint64(0);
            QTest::newRow("m:ss.mmm") << "1:23.456" << qint64(0) << qint64(83456);
            QTest::newRow("mm:ss.mmm") << "01:23.456" << qint64(0) << qint64(83456);
            QTest::newRow("m:ss") << "1:23" << qint64(0) << qint64(83000);
            QTest::newRow("m:s") << "1:5" << qint64(0) << qint64(65000);
            QTest::newRow("fraction .5") << "0:01.5" << qint64(0) << qint64(1500);
            QTest::newRow("fraction .05") << "0:01.05" << qint64(0) << qint64(1050);
            QTest::newRow("osu") << "01:23:456" << qint64(0) << qint64(83456);
            QTest::newRow("osu copy") << "01:23:456 (1,2,3) - " << qint64(0) << qint64(83456);
            QTest::newRow("osu copy, no objects") << "00:10:000 - " << qint64(0) << qint64(10000);
            QTest::newRow("seconds") << "12.5s" << qint64(0) << qint64(12500);
            QTest::newRow("seconds, space") << "3 s" << qint64(0) << qint64(3000);
            QTest::newRow("plus ms") << "+500" << qint64(1000) << qint64(1500);
            QTest::newRow("minus ms") << "-250" << qint64(1000) << qint64(750);
            QTest::newRow("minus minute") << "-1:00" << qint64(90000) << qint64(30000);
            QTest::newRow("plus seconds") << "+ 2s" << qint64(0) << qint64(2000);
            QTest::newRow("relative below 0") << "-500" << qint64(100) << qint64(-400);
        }

        void parses_accepted_formats(){
            QFETCH(QString, input);
            QFETCH(qint64, current);
            QFETCH(qint64, expected);

            const auto result = parse_time_input(input, current);
            QVERIFY2(result.has_value(), qPrintable(input));
            QCOMPARE(*result, expected);
        }

        void rejects_garbage_data(){
            QTest::addColumn<QString>("input");

            QTest::newRow("empty") << "";
            QTest::newRow("spaces") << "   ";
            QTest::newRow("word") << "abc";
            QTest::newRow("sign only") << "+";
            QTest::newRow("seconds over 59") << "1:60";
            QTest::newRow("osu seconds over 59") << "00:75:000";
            QTest::newRow("fraction too long") << "1:23.4567";
            QTest::newRow("decimal ms") << "123.4";
            QTest::newRow("three colons") << "1:2:3:4";
            QTest::newRow("trailing junk") << "1000ms";
            QTest::newRow("beyond 24h") << "86400001";
            QTest::newRow("huge") << "99999999999999";
            QTest::newRow("double sign") << "+-5";
        }

        void rejects_garbage(){
            QFETCH(QString, input);
            QVERIFY2(!parse_time_input(input, 1000).has_value(), qPrintable(input));
        }

        void round_trips(){
            for(qint64 ms : {qint64(0), qint64(1), qint64(59999), qint64(60000), qint64(3723004)}){
                QCOMPARE(parse_time_input(format_osu_timestamp(ms), 0), std::optional<qint64>(ms));
                QCOMPARE(parse_time_input(QString::number(ms), 0), std::optional<qint64>(ms));
            }
        }
};

COSBY_TEST(TestTimeFormat)

class TestBeatSnap : public QObject {
    Q_OBJECT

    private slots:
        void ticks_take_the_simplest_division(){
            // 1/8 grid: beat, 1/8, 1/4, 1/8, 1/2, 1/8, 1/4, 1/8, next beat
            const int expected[] = {1, 8, 4, 8, 2, 8, 4, 8, 1};
            for(int k = 0; k <= 8; ++k){
                QCOMPARE(beat_division(k, 8), expected[k]);
            }
        }

        void triplet_grids(){
            // 1/6: beat, 1/6, 1/3, 1/2, 1/3, 1/6
            const int expected[] = {1, 6, 3, 2, 3, 6};
            for(int k = 0; k < 6; ++k){
                QCOMPARE(beat_division(k, 6), expected[k]);
            }
            QCOMPARE(beat_division(4, 12), 3);
            QCOMPARE(beat_division(3, 12), 4);
        }

        void negative_ticks_and_whole_beats(){
            QCOMPARE(beat_division(-1, 4), 4);
            QCOMPARE(beat_division(-2, 4), 2);
            QCOMPARE(beat_division(-8, 4), 1);
            QCOMPARE(beat_division(7, 1), 1);
            QCOMPARE(beat_division(5, 0), 1);
        }

        void colours_match_osu(){
            QCOMPARE(beat_division_color(1), QColor(Qt::white));
            QVERIFY(beat_division_color(2) != beat_division_color(4));
            QVERIFY(beat_division_color(3) != beat_division_color(6));
            QCOMPARE(beat_division_color(32), beat_division_color(5));     // no colour: grey
        }
};

COSBY_TEST(TestBeatSnap)

namespace {
    // Layout constants mirrored from TimelineView.
    constexpr int row_height = 22;
    constexpr int header_width = 220;
    constexpr int footer_height = 24;

    int row_y(int row){
        return row * row_height + row_height / 2;
    }

    // make_view()'s tracks are 220..900 px (no scrollbar for 6 rows); the
    // playhead is in their middle.
    constexpr int center = header_width + (900 - header_width) / 2;

    // The time at an x, by an exact (Alt) click there.
    qint64 time_at(TimelineView* view, int x){
        QSignalSpy spy(view, &TimelineView::requestSeek);
        QTest::mouseClick(view, Qt::LeftButton, Qt::AltModifier, QPoint(x, row_y(1)));
        return spy.count() == 1 ? spy.first().at(0).toLongLong() : LLONG_MIN;
    }

    command fade(int t0, int t1){
        command cmd;
        cmd.type = cmd_t::fade;
        cmd.t0 = t0;
        cmd.t1 = t1;
        return cmd;
    }

    // Rows (all collapsed groups):
    //   0 Background   1 bg.jpg (line 1)
    //   2 Foreground   3 p.png ×3 (line 2)
    //   4 Overlay      5 flash (line 7)
    scene sample_scene(){
        scene sc;

        auto add = [&sc](const QString& path, layer_t layer, int line, const QString& name = {}){
            const qsizetype i = sc.add_sprite(path, layer, origin_t::center, 0, 0);
            sc.sprites[i].source.line = line;
            sc.sprites[i].name = name;
            sc.sprites[i].cmds = {fade(0, 4000)};
        };

        add("bg.jpg", layer_t::background, 1);
        for(int i = 0; i < 3; ++i){
            add("p.png", layer_t::foreground, 2);
        }
        add("f.png", layer_t::overlay, 7, "flash");

        return sc;
    }

    void activate(QWidget& w){
        w.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&w));
    }

    // Opens the time box by clicking the time, like a user would.
    QLineEdit* open_field(TimelineView& view){
        QTest::mouseClick(&view, Qt::LeftButton, {}, view.timeLabelRect().center());
        return view.timeField();
    }
}

class TestTimelineView : public QObject {
    Q_OBJECT

    private:
        std::unique_ptr<TimelineView> make_view(){
            auto view = std::make_unique<TimelineView>();
            view->resize(900, 400);
            view->setBeatGrid(beat_grid({{100, 500, 4}}));     // 120 BPM from 100 ms
            view->setSubdivision(1);
            view->show();

            const scene sc = sample_scene();
            view->setScene(&sc);

            return view;
        }

    private slots:
        void clicking_the_arrow_expands_a_group(){
            auto view = make_view();
            QCOMPARE(view->model().rows().size(), qsizetype(6));

            QTest::mouseClick(view.get(), Qt::LeftButton, {}, QPoint(6 + 14 + 4, row_y(3)));

            QCOMPARE(view->model().rows().size(), qsizetype(9));
            QVERIFY(view->model().rows().at(3).expanded);
        }

        void the_hint_shows_in_the_left_column_while_empty(){
            const QString hint = "Press F5 (or Run) to run the script";

            TimelineView view;
            view.resize(900, 400);
            view.show();
            const QImage without = view.grab().toImage();

            view.setEmptyHint(hint);
            QCOMPARE(view.emptyHint(), hint);
            const QImage with = view.grab().toImage();

            // Only the left column changed: the tracks stay clean.
            bool in_header = false;
            for(int y = 0; y < with.height(); ++y){
                for(int x = 0; x < with.width(); ++x){
                    if(with.pixelColor(x, y) != without.pixelColor(x, y)){
                        QVERIFY2(x < 220, qPrintable(QString("changed at %1,%2").arg(x).arg(y)));
                        in_header = true;
                    }
                }
            }
            QVERIFY(in_header);

            // With rows there's nothing to hint at.
            const scene sc = sample_scene();
            view.setScene(&sc);
            const QImage rows_with_hint = view.grab().toImage();
            view.setEmptyHint({});
            QCOMPARE(view.grab().toImage(), rows_with_hint);
        }

        void the_compact_strip_has_coloured_ticks_samples_and_sprites(){
            auto view = make_view();
            view->setSubdivision(2);

            scene sc = sample_scene();
            sample smp;
            smp.time = 1500;
            sc.samples << smp;
            view->setScene(&sc);

            QSignalSpy changed(view.get(), &TimelineView::compactChanged);
            view->setCompact(true);
            QCOMPARE(changed.count(), 1);
            QVERIFY(view->compactAction()->isChecked());
            // Only the view changes; the panel keeps its size.
            QCOMPARE(view->size(), QSize(900, 400));

            constexpr int strip_height = 70;
            view->resize(900, strip_height);
            view->setPlayheadMs(2000);
            const QImage image = view->grab().toImage();

            // No names column: the strip starts at the left edge.
            // Along the bottom of the ticks: white beats and red 1/2 ticks.
            int white = 0, red = 0;
            for(int x = 0; x < image.width(); ++x){
                const QColor c = image.pixelColor(x, strip_height - footer_height - 2);
                white += c.red() > 200 && c.green() > 200 && c.blue() > 200;
                red += c.red() > 180 && c.green() < 80 && c.blue() < 80;
            }
            QVERIFY(white > 0);
            QVERIFY(red > 0);

            // The playhead (the middle) is at 2000 ms, so the sample's
            // diamond at 1500 ms (cyan) is left of it...
            int cyan_x = -1;
            for(int x = 0; x < image.width(); ++x){
                const QColor c = image.pixelColor(x, 21);
                if(c.red() < 120 && c.green() > 170 && c.blue() > 170){
                    cyan_x = x;
                    break;
                }
            }
            QVERIFY(cyan_x > 0);
            QVERIFY(cyan_x < image.width() / 2);

            // ...and the sprites band covers the middle (sprites live 0..4000).
            const QColor band = image.pixelColor(image.width() / 2 - 20, 9);
            QVERIFY2(band != image.pixelColor(image.width() / 2 - 20, 2), qPrintable(band.name()));

            // No rows to click on.
            QSignalSpy lines(view.get(), &TimelineView::sourceActivated);
            QTest::mouseDClick(view.get(), Qt::LeftButton, {}, QPoint(120, 20));
            QCOMPARE(lines.count(), 0);

            // The action switches back.
            view->compactAction()->trigger();
            QVERIFY(!view->isCompact());
            QCOMPARE(changed.count(), 2);
        }

        void it_can_be_squeezed_to_nothing(){
            TimelineView view;
            QCOMPARE(view.minimumSizeHint(), QSize(0, 0));

            // Painting any size is safe, rows or not.
            const scene sc = sample_scene();
            view.setScene(&sc);
            for(const QSize size : {QSize(1, 1), QSize(300, 10), QSize(900, 30)}){
                view.resize(size);
                view.grab();
                view.setCompact(!view.isCompact());
                view.grab();
            }
        }

        void the_compact_strip_shows_the_hint(){
            TimelineView view;
            view.resize(900, 70);
            view.setCompact(true);
            view.show();
            const QImage without = view.grab().toImage();

            view.setEmptyHint("Press F5 (or Run) to run the script");
            const QImage with = view.grab().toImage();

            // Left of the playhead, above the time bar.
            bool changed = false;
            for(int y = 0; y < with.height(); ++y){
                for(int x = 0; x < with.width(); ++x){
                    if(with.pixelColor(x, y) != without.pixelColor(x, y)){
                        QVERIFY2(x < with.width() / 2 && y < with.height() - footer_height,
                                qPrintable(QString("changed at %1,%2").arg(x).arg(y)));
                        changed = true;
                    }
                }
            }
            QVERIFY(changed);
        }

        void the_wheel_seeks_in_compact_mode(){
            auto view = make_view();
            view->setCompact(true);
            view->setPlayheadMs(1000);
            QSignalSpy spy(view.get(), &TimelineView::requestSeek);

            QWheelEvent down(QPointF(400, 20), view->mapToGlobal(QPointF(400, 20)), {}, QPoint(0, -120),
                    Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(view.get(), &down);

            QCOMPARE(spy.count(), 1);
            QVERIFY(spy.first().at(0).toLongLong() > 1000);    // down = later, like osu!
        }

        void paints_loops_triggers_and_samples(){
            scene sc;
            const qsizetype i = sc.add_sprite("a.png", layer_t::foreground, origin_t::center, 0, 0);
            sc.sprites[i].source.line = 1;
            sc.sprites[i].cmds = {fade(0, 100)};

            loop_group many;
            many.count = 1000000;              // ticks must not be drawn one by one
            many.cmds << fade(0, 10);
            loop_group few;
            few.start = 200;
            few.count = 4;
            few.cmds << fade(0, 500);
            sc.sprites[i].loops << many << few << loop_group{};

            trigger_group trigger;
            trigger.trigger = "Passing";
            trigger.end = 3000;
            sc.sprites[i].triggers << trigger;
            sc.samples << sample{1500, layer_t::foreground, "hit.wav", 100, {QString(), 2}};

            TimelineView view;
            view.resize(900, 400);
            view.show();
            view.setScene(&sc);
            QTest::mouseClick(&view, Qt::LeftButton, {}, QPoint(6 + 14 + 4, row_y(1)));   // expand a.png

            QCOMPARE(view.model().rows().size(), qsizetype(6));     // layer, sprite, Fade, Loops, Triggers, Samples
            QVERIFY(!view.grab().isNull());
        }

        void clicking_a_label_only_selects(){
            auto view = make_view();

            QTest::mouseClick(view.get(), Qt::LeftButton, {}, QPoint(120, row_y(3)));

            QCOMPARE(view->model().rows().size(), qsizetype(6));
        }

        void double_click_opens_the_creating_line(){
            auto view = make_view();
            QSignalSpy spy(view.get(), &TimelineView::sourceActivated);

            QTest::mouseDClick(view.get(), Qt::LeftButton, {}, QPoint(120, row_y(3)));
            QTest::mouseDClick(view.get(), Qt::LeftButton, {}, QPoint(header_width + 200, row_y(5)));

            QCOMPARE(spy.count(), 2);
            QCOMPARE(spy.at(0).at(0).value<source_location>().line, 2);
            QCOMPARE(spy.at(1).at(0).value<source_location>().line, 7);
        }

        void double_click_on_a_layer_toggles_it(){
            auto view = make_view();
            QSignalSpy spy(view.get(), &TimelineView::sourceActivated);

            QTest::mouseDClick(view.get(), Qt::LeftButton, {}, QPoint(120, row_y(0)));

            QCOMPARE(spy.count(), 0);
            QVERIFY(!view->model().rows().at(0).expanded);
        }

        void eye_hides_and_shows_a_layer(){
            auto view = make_view();
            QSignalSpy spy(view.get(), &TimelineView::layerVisibilityChanged);

            const QPoint eye(header_width - 24 + 9, row_y(0));
            QTest::mouseClick(view.get(), Qt::LeftButton, {}, eye);

            QCOMPARE(spy.count(), 1);
            QCOMPARE(spy.at(0).at(0).value<layer_t>(), layer_t::background);
            QCOMPARE(spy.at(0).at(1).toBool(), false);

            // The eye doesn't expand/collapse the layer.
            QVERIFY(view->model().rows().at(0).expanded);

            view->showAllLayers();
            QCOMPARE(spy.count(), 2);
            QCOMPARE(spy.at(1).at(1).toBool(), true);
        }

        void clicking_the_tracks_seeks_on_the_beat_grid(){
            auto view = make_view();
            QSignalSpy spy(view.get(), &TimelineView::requestSeek);

            for(int x : {header_width + 37, header_width + 211, header_width + 400}){
                QTest::mouseClick(view.get(), Qt::LeftButton, {}, QPoint(x, row_y(1)));
            }

            QCOMPARE(spy.count(), 3);

            for(const auto& call : spy){
                const qint64 ms = call.at(0).toLongLong();
                // Beats are at 100 + k * 500.
                QCOMPARE(((ms - 100) % 500 + 500) % 500, qint64(0));
            }

            // Alt turns snapping off.
            QTest::mouseClick(view.get(), Qt::LeftButton, Qt::AltModifier, QPoint(header_width + 211, row_y(1)));
            QCOMPARE(spy.count(), 4);
        }

        void the_playhead_stays_in_the_middle(){
            auto view = make_view();

            for(qint64 t : {qint64(0), qint64(250), qint64(3000), qint64(-800)}){
                view->setPlayheadMs(t);
                QCOMPARE(time_at(view.get(), center), t);

                // Drawn there too, from top to bottom; near 0 the left half
                // is the time before the song.
                const QImage image = view->grab().toImage();
                const QColor c = image.pixelColor(center, 200);
                QVERIFY2(c.red() > 180 && c.green() > 140 && c.blue() < 90, qPrintable(c.name()));
            }

            // Moving the playhead moves the content: the same x is later.
            view->setPlayheadMs(0);
            const qint64 before = time_at(view.get(), center + 100);
            view->setPlayheadMs(1000);
            QCOMPARE(time_at(view.get(), center + 100), before + 1000);
        }

        void dragging_slides_the_timeline(){
            auto view = make_view();
            view->setPlayheadMs(2000);
            const qint64 left_of_center = time_at(view.get(), center - 250);

            QSignalSpy started(view.get(), &TimelineView::scrubStarted);
            QSignalSpy finished(view.get(), &TimelineView::scrubFinished);
            QSignalSpy spy(view.get(), &TimelineView::requestSeek);

            // Dragging right by 250 px brings what was 250 px left of the
            // playhead to it. The view doesn't follow here (nothing answers
            // requestSeek), which is the worst case: still measured from the
            // press, so it can't run away.
            QTest::mousePress(view.get(), Qt::LeftButton, {}, QPoint(center, 10));
            QTest::mouseMove(view.get(), QPoint(center + 100, 10));
            QTest::mouseMove(view.get(), QPoint(center + 250, 10));
            QTest::mouseRelease(view.get(), Qt::LeftButton, {}, QPoint(center + 250, 10));

            QCOMPARE(started.count(), 1);
            QCOMPARE(finished.count(), 1);
            QCOMPARE(spy.count(), 2);
            QVERIFY(spy.first().at(0).toLongLong() < 2000);
            QVERIFY(qAbs(spy.last().at(0).toLongLong() - left_of_center) <= 1);
        }

        void zooming_keeps_the_playhead_in_place(){
            auto view = make_view();
            view->setPlayheadMs(1234);
            const qint64 span_before = time_at(view.get(), center + 200) - 1234;

            QWheelEvent zoom(QPointF(300, 60), view->mapToGlobal(QPointF(300, 60)), {}, QPoint(0, 120),
                    Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(view.get(), &zoom);

            QCOMPARE(time_at(view.get(), center), qint64(1234));
            QVERIFY(time_at(view.get(), center + 200) - 1234 < span_before);    // zoomed in
        }

        void first_scene_is_fitted(){
            auto view = make_view();

            // Fitted to 0..4000 ms plus 3% each side across the tracks.
            const qint64 span = time_at(view.get(), view->width() - 1) - time_at(view.get(), header_width);
            QVERIFY2(span > 4100 && span < 4400, qPrintable(QString::number(span)));
        }

        void clearing_shows_no_rows(){
            auto view = make_view();
            view->setScene(nullptr);

            QVERIFY(view->model().rows().isEmpty());

            // Clicks on an empty timeline are harmless.
            QTest::mouseDClick(view.get(), Qt::LeftButton, {}, QPoint(120, row_y(0)));
        }

        void wheel_and_zoom_do_not_lose_rows(){
            auto view = make_view();
            // 56 px of tracks for 132 px of rows: one wheel notch (66 px) fits.
            view->resize(900, 80);

            QWheelEvent down(QPointF(400, 60), view->mapToGlobal(QPointF(400, 60)), {}, QPoint(0, -120),
                    Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(view.get(), &down);

            QWheelEvent zoom(QPointF(400, 60), view->mapToGlobal(QPointF(400, 60)), {}, QPoint(0, 120),
                    Qt::NoButton, Qt::ControlModifier, Qt::NoScrollPhase, false);
            QCoreApplication::sendEvent(view.get(), &zoom);

            // Scrolled down by 3 rows: the first visible row is now "p.png ×3" (line 2).
            QSignalSpy spy(view.get(), &TimelineView::sourceActivated);
            QTest::mouseDClick(view.get(), Qt::LeftButton, {}, QPoint(120, row_y(0)));
            QCOMPARE(spy.count(), 1);
            QCOMPARE(spy.first().at(0).value<source_location>().line, 2);
        }

        // Footer: "00:12:345" as plain text; clicking opens a box with the ms.

        void the_time_is_text_until_clicked(){
            auto view = make_view();
            view->setPlayheadMs(83456);

            QVERIFY(!view->timeField()->isVisible());
            QVERIFY(view->timeLabelRect().top() >= view->height() - footer_height);
            QVERIFY(view->timeLabelRect().right() < header_width);
        }

        void clicking_the_time_opens_it_in_ms_without_copying(){
            auto view = make_view();
            activate(*view);
            view->setPlayheadMs(83456);
            QGuiApplication::clipboard()->setText("untouched");

            QTest::mouseClick(view.get(), Qt::LeftButton, {}, view->timeLabelRect().center());

            QLineEdit* field = view->timeField();
            QVERIFY(field->isVisible());
            QVERIFY(field->hasFocus());
            QCOMPARE(field->text(), QString("83456"));
            QCOMPARE(field->selectedText(), field->text());
            QCOMPARE(QGuiApplication::clipboard()->text(), QString("untouched"));
        }

        void typing_a_time_and_enter_seeks_exactly(){
            auto view = make_view();
            QSignalSpy spy(view.get(), &TimelineView::requestSeek);
            QLineEdit* field = open_field(*view);

            QTest::keyClicks(field, "1:02.5");      // replaces the selection
            QTest::keyClick(field, Qt::Key_Return);

            QCOMPARE(spy.count(), 1);
            QCOMPARE(spy.first().at(0).toLongLong(), qint64(62500));   // not snapped
            QVERIFY(!field->isVisible());
        }

        void osu_timestamps_can_be_pasted(){
            auto view = make_view();
            QSignalSpy spy(view.get(), &TimelineView::requestSeek);
            QLineEdit* field = open_field(*view);

            QTest::keyClicks(field, "00:12:345 (1,2) - ");
            QTest::keyClick(field, Qt::Key_Enter);

            QCOMPARE(spy.count(), 1);
            QCOMPARE(spy.first().at(0).toLongLong(), qint64(12345));
        }

        void invalid_input_stays_open_and_does_not_seek(){
            auto view = make_view();
            QSignalSpy spy(view.get(), &TimelineView::requestSeek);
            QLineEdit* field = open_field(*view);

            QTest::keyClicks(field, "soon");
            QTest::keyClick(field, Qt::Key_Return);

            QCOMPARE(spy.count(), 0);
            QVERIFY(field->isVisible());
            QVERIFY(field->property("invalid").toBool());
            QCOMPARE(field->text(), QString("soon"));      // kept, so it can be fixed

            QTest::keyClick(field, Qt::Key_Backspace);
            QVERIFY(!field->property("invalid").toBool());
        }

        void escape_closes_without_seeking(){
            auto view = make_view();
            QSignalSpy spy(view.get(), &TimelineView::requestSeek);
            QLineEdit* field = open_field(*view);

            QTest::keyClicks(field, "999");
            QTest::keyClick(field, Qt::Key_Escape);

            QCOMPARE(spy.count(), 0);
            QVERIFY(!field->isVisible());
        }

        void clicking_elsewhere_closes_it(){
            auto view = make_view();
            activate(*view);
            QLineEdit* field = open_field(*view);

            QTest::keyClicks(field, "77");
            view->setFocus();

            QTRY_VERIFY(!field->isVisible());
        }

        void playback_does_not_overwrite_typing(){
            auto view = make_view();
            QLineEdit* field = open_field(*view);

            QTest::keyClicks(field, "12");
            view->setPlayheadMs(5000);

            QCOMPARE(field->text(), QString("12"));
        }

        void playback_keeps_the_ms_selected(){
            auto view = make_view();
            QLineEdit* field = open_field(*view);

            view->setPlayheadMs(5000);

            QCOMPARE(field->text(), QString("5000"));
            QCOMPARE(field->selectedText(), field->text());
        }

        void arrows_step_on_the_grid(){
            auto view = make_view();
            view->setSubdivision(4);    // 125 ms ticks from 100
            QSignalSpy spy(view.get(), &TimelineView::requestSeek);
            QLineEdit* field = open_field(*view);

            view->setPlayheadMs(100);
            QTest::keyClick(field, Qt::Key_Up);
            QCOMPARE(field->text(), QString("225"));

            view->setPlayheadMs(130);  // off the grid
            QTest::keyClick(field, Qt::Key_Down);
            view->setPlayheadMs(100);
            QTest::keyClick(field, Qt::Key_Up, Qt::ShiftModifier);
            view->setPlayheadMs(130);
            QTest::keyClick(field, Qt::Key_Down, Qt::ShiftModifier);

            QCOMPARE(spy.count(), 4);
            QCOMPARE(spy.at(0).at(0).toLongLong(), qint64(225));
            QCOMPARE(spy.at(1).at(0).toLongLong(), qint64(100));
            QCOMPARE(spy.at(2).at(0).toLongLong(), qint64(600));
            QCOMPARE(spy.at(3).at(0).toLongLong(), qint64(100));
            QVERIFY(field->isVisible());   // stays open for more steps
        }

        void arrows_do_not_get_stuck_on_fractional_ticks(){
            auto view = make_view();
            view->setBeatGrid(beat_grid({{0, 1000.0 / 3, 4}}));    // 180 BPM, 333.33 ms beats
            view->setSubdivision(2);    // 166.67 ms ticks
            QSignalSpy spy(view.get(), &TimelineView::requestSeek);
            QLineEdit* field = open_field(*view);

            view->setPlayheadMs(167);   // tick 1, rounded
            QTest::keyClick(field, Qt::Key_Down);
            view->setPlayheadMs(167);
            QTest::keyClick(field, Qt::Key_Up);

            QCOMPARE(spy.at(0).at(0).toLongLong(), qint64(0));
            QCOMPARE(spy.at(1).at(0).toLongLong(), qint64(333));
        }

        void arrows_follow_bpm_changes(){
            auto view = make_view();
            // 120 BPM from 100 ms, then 200 BPM from 1300: beats 1100, 1300, 1600.
            view->setBeatGrid(beat_grid({{100, 500, 4}, {1300, 300, 4}}));
            QSignalSpy spy(view.get(), &TimelineView::requestSeek);
            QLineEdit* field = open_field(*view);

            view->setPlayheadMs(1100);
            QTest::keyClick(field, Qt::Key_Up);
            view->setPlayheadMs(1300);
            QTest::keyClick(field, Qt::Key_Up);
            view->setPlayheadMs(1300);
            QTest::keyClick(field, Qt::Key_Down);

            QCOMPARE(spy.count(), 3);
            QCOMPARE(spy.at(0).at(0).toLongLong(), qint64(1300));
            QCOMPARE(spy.at(1).at(0).toLongLong(), qint64(1600));
            QCOMPARE(spy.at(2).at(0).toLongLong(), qint64(1100));
        }

        void space_types_in_the_box_but_plays_elsewhere(){
            auto view = make_view();
            QAction play(view.get());
            play.setShortcut(Qt::Key_Space);
            play.setShortcutContext(Qt::WidgetWithChildrenShortcut);
            view->addAction(&play);
            QSignalSpy triggered(&play, &QAction::triggered);
            activate(*view);

            // Control: on the timeline itself, Space plays.
            view->setFocus();
            QTest::keyClick(view.get(), Qt::Key_Space);
            QCOMPARE(triggered.count(), 1);

            QLineEdit* field = open_field(*view);
            field->end(false);
            QTest::keyClick(field, Qt::Key_Space);

            QCOMPARE(triggered.count(), 1);
            QCOMPARE(field->text(), QString("0 "));
        }

        void ctrl_g_opens_the_box(){
            auto view = make_view();
            activate(*view);
            view->setPlayheadMs(4321);

            view->setFocus();
            QTest::keyClick(view.get(), Qt::Key_G, Qt::ControlModifier);

            QLineEdit* field = view->timeField();
            QVERIFY(field->isVisible());
            QVERIFY(field->hasFocus());
            QCOMPARE(field->selectedText(), QString("4321"));
        }

        void footer_clicks_beside_the_time_do_nothing(){
            auto view = make_view();
            QSignalSpy seek(view.get(), &TimelineView::requestSeek);
            QSignalSpy open(view.get(), &TimelineView::sourceActivated);

            const QPoint in_footer(header_width + 100, view->height() - footer_height / 2);
            QTest::mouseClick(view.get(), Qt::LeftButton, {}, in_footer);
            QTest::mouseDClick(view.get(), Qt::LeftButton, {}, in_footer);

            QCOMPARE(seek.count(), 0);
            QCOMPARE(open.count(), 0);
            QVERIFY(!view->timeField()->isVisible());
        }

        // Footer, right side: the status (what the last run made).

        void the_status_sits_at_the_footers_right_edge(){
            auto view = make_view();
            view->setStatus({"12 sprites · 40 commands · .osb 3 KB", "12 sprites"});

            QCOMPARE(view->shownStatus(), QString("12 sprites · 40 commands · .osb 3 KB"));
            const QRect status = view->statusRect();
            QVERIFY(status.top() >= view->height() - footer_height);
            QVERIFY(status.right() < view->width() && status.right() > view->width() - 20);
            QVERIFY(status.left() > header_width);     // clear of the time and the compact button
        }

        void a_narrow_footer_shows_a_shorter_status_or_none(){
            auto view = make_view();
            const QString full(120, 'x');
            view->setStatus({full, "12 sprites"});
            QCOMPARE(view->shownStatus(), QString("12 sprites"));

            view->resize(header_width + 20, 400);
            QCOMPARE(view->shownStatus(), QString());
            QVERIFY(view->statusRect().isNull());
        }

        void the_status_stays_in_compact_mode(){
            auto view = make_view();
            view->setStatus({"12 sprites"});
            view->setCompact(true);
            view->resize(900, TimelineView::compactHeight());

            QCOMPARE(view->shownStatus(), QString("12 sprites"));
            QVERIFY(view->statusRect().top() >= view->height() - footer_height);
        }

        void hovering_the_status_shows_its_details(){
            auto view = make_view();
            view->setStatus({"12 sprites"}, "Script ran in 5 ms");

            const QPoint at = view->statusRect().center();
            QHelpEvent help(QEvent::ToolTip, at, view->mapToGlobal(at));
            QApplication::sendEvent(view.get(), &help);

            QCOMPARE(QToolTip::text(), QString("Script ran in 5 ms"));
            QToolTip::hideText();
        }

        void an_empty_status_clears_it(){
            auto view = make_view();
            view->setStatus({"12 sprites"});
            view->setStatus({});

            QCOMPARE(view->shownStatus(), QString());
        }
};

COSBY_TEST(TestTimelineView)

#include "test_timeline.moc"
