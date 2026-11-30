#include "core/scene_stats.h"
#include "core/osb_writer.h"
#include "cosby_test.h"

#include <QtTest>

namespace {
    command fade(int t0, int t1){
        command cmd;
        cmd.type = cmd_t::fade;
        cmd.t0 = t0;
        cmd.t1 = t1;
        cmd.v1 = 1;
        return cmd;
    }

    // 3 sprites (Background 1, Foreground 2) with 6 commands, 1 sample.
    scene sample_scene(){
        scene sc;

        const qsizetype bg = sc.add_sprite("bg.jpg", layer_t::background, origin_t::center, 320, 240);
        sc.sprites[bg].cmds = {fade(0, 1000)};

        for(int i = 0; i < 2; ++i){
            const qsizetype s = sc.add_sprite("star.png", layer_t::foreground, origin_t::center, 0, 0);
            sc.sprites[s].cmds = {fade(0, 500)};
        }

        // Loops and triggers count their own commands once, not per repeat.
        loop_group loop;
        loop.count = 10;
        loop.cmds = {fade(0, 100), fade(100, 200)};
        sc.sprites[1].loops = {loop};

        trigger_group trigger;
        trigger.trigger = "HitSoundClap";
        trigger.end = 5000;
        trigger.cmds = {fade(0, 50)};
        sc.sprites[2].triggers = {trigger};

        sample hit;
        hit.path = "hit.wav";
        sc.samples = {hit};

        return sc;
    }
}

class TestSceneStats : public QObject {
    Q_OBJECT

    private slots:
        void counts_sprites_commands_and_samples(){
            const scene_stats stats = measure_scene(sample_scene());

            QCOMPARE(stats.sprites, 3);
            QCOMPARE(stats.commands, 6);
            QCOMPARE(stats.samples, 1);
            QCOMPARE(stats.sprites_per_layer[size_t(layer_t::background)], 1);
            QCOMPARE(stats.sprites_per_layer[size_t(layer_t::foreground)], 2);
            QCOMPARE(stats.sprites_per_layer[size_t(layer_t::overlay)], 0);
        }

        void the_osb_size_is_the_exported_file(){
            const scene sc = sample_scene();
            QCOMPARE(measure_scene(sc).osb_bytes, -1);     // left to osb_size()
            QCOMPARE(osb_size(sc), qint64(write_osb(sc).toUtf8().size()));
        }

        void an_empty_scene_is_empty_and_has_no_texts(){
            const scene_stats stats = measure_scene(scene{});

            QVERIFY(stats.is_empty());
            QVERIFY(scene_stats_texts(stats).isEmpty());
        }

        void texts_leave_out_the_osb_until_its_size_is_known(){
            scene_stats stats;
            stats.sprites = 3;
            stats.commands = 6;

            QCOMPARE(scene_stats_texts(stats), QStringList({"3 sprites · 6 commands", "3 sprites"}));
            QVERIFY(scene_stats_details(stats, 0).endsWith(".osb: working out the size..."));
        }

        void texts_go_from_longest_to_shortest(){
            scene_stats stats;
            stats.sprites = 1204;
            stats.commands = 18530;
            stats.samples = 12;
            stats.osb_bytes = qint64(2.1 * 1024 * 1024);

            QCOMPARE(scene_stats_texts(stats), QStringList({
                    "1,204 sprites · 18,530 commands · 12 samples · .osb 2.1 MB",
                    "1,204 sprites · .osb 2.1 MB",
                    "1,204 sprites"}));
        }

        void texts_leave_out_samples_when_there_are_none_and_use_singulars(){
            scene_stats stats;
            stats.sprites = 1;
            stats.commands = 1;
            stats.osb_bytes = 512;

            QCOMPARE(scene_stats_texts(stats).first(), QString("1 sprite · 1 command · .osb 512 bytes"));
        }

        void samples_alone_still_show(){
            scene_stats stats;
            stats.samples = 2;
            stats.osb_bytes = 80;

            QCOMPARE(scene_stats_texts(stats).first(), QString("0 sprites · 0 commands · 2 samples · .osb 80 bytes"));
        }

        void details_list_the_run_time_layers_and_exact_size(){
            scene_stats stats = measure_scene(sample_scene());
            stats.osb_bytes = osb_size(sample_scene());
            const QStringList lines = scene_stats_details(stats, 1234).split('\n');

            QCOMPARE(lines.size(), 5);
            QCOMPARE(lines[0], QString("Script ran in 1,234 ms"));
            QCOMPARE(lines[1], QString("Sprites: 3 (Background 1, Foreground 2)"));
            QCOMPARE(lines[2], QString("Commands: 6"));
            QCOMPARE(lines[3], QString("Samples: 1"));
            QVERIFY(lines[4].startsWith(".osb: "));
            QVERIFY(lines[4].endsWith(QString("(%1 bytes)").arg(stats.osb_bytes)));
            QVERIFY(stats.osb_bytes < 1000);    // so no group separator above
        }

        void details_lists_layers_in_osu_order(){
            scene_stats stats;
            stats.sprites = 4;
            stats.sprites_per_layer[size_t(layer_t::overlay)] = 1;
            stats.sprites_per_layer[size_t(layer_t::foreground)] = 1;
            stats.sprites_per_layer[size_t(layer_t::pass)] = 1;
            stats.sprites_per_layer[size_t(layer_t::fail)] = 1;

            QVERIFY(scene_stats_details(stats, 0).contains("(Fail 1, Pass 1, Foreground 1, Overlay 1)"));
        }

        void a_large_osb_gets_a_note(){
            scene_stats stats;
            stats.sprites = 1;
            stats.osb_bytes = large_osb_bytes - 1;
            QVERIFY(!scene_stats_details(stats, 0).contains("large"));

            stats.osb_bytes = large_osb_bytes;
            QVERIFY(scene_stats_details(stats, 0).contains("large storyboard"));
        }
};

COSBY_TEST(TestSceneStats)
#include "test_scene_stats.moc"
