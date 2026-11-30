#include "core/beat_grid.h"
#include "cosby_test.h"

#include <QtTest>

#include <cmath>

namespace {
    // 120 BPM from 1000 ms, 4/4; then 200 BPM (300 ms beats) from 3200 ms, 3/4.
    beat_grid two_sections(){
        return beat_grid({{1000, 500, 4}, {3200, 300, 3}});
    }

    QList<double> times(const QList<grid_tick>& ticks){
        QList<double> out;
        for(const grid_tick& tick : ticks){
            out.append(tick.time);
        }
        return out;
    }
}

class TestBeatGrid : public QObject {
    Q_OBJECT

    private slots:
        void is_180_bpm_from_zero_without_red_lines(){
            const beat_grid grid;

            QCOMPARE(grid.sections().size(), qsizetype(1));
            QCOMPARE(grid.bpm_at(12345), 180.0);
            QCOMPARE(grid.snap(340, 1), 1000.0 / 3);
        }

        void drops_bad_sections_and_sorts_the_rest(){
            const beat_grid grid({{5000, 400, 4}, {0, 0, 4}, {1000, -50, 4}, {2000, 500, 0}});

            QCOMPARE(grid.sections().size(), qsizetype(2));
            QCOMPARE(grid.sections().at(0).time, 2000.0);
            QCOMPARE(grid.sections().at(0).meter, 1);       // at least 1
            QCOMPARE(grid.sections().at(1).time, 5000.0);
        }

        void the_later_of_two_red_lines_at_one_time_wins(){
            const beat_grid grid({{1000, 500, 4}, {1000, 250, 4}});

            QCOMPARE(grid.sections().size(), qsizetype(1));
            QCOMPARE(grid.beat_length_at(1000), 250.0);
        }

        void without_valid_sections_it_is_the_default(){
            QCOMPARE(beat_grid({{0, -1, 4}}), beat_grid());
        }

        void each_red_line_sets_the_bpm_from_its_time(){
            const beat_grid grid = two_sections();

            QCOMPARE(grid.bpm_at(0), 120.0);         // the first one runs back
            QCOMPARE(grid.bpm_at(3199), 120.0);
            QCOMPARE(grid.bpm_at(3200), 200.0);
            QCOMPARE(grid.beat_length_at(99999), 300.0);
            QCOMPARE(grid.section_index_at(3200), qsizetype(1));
            QCOMPARE(grid.section_end(0), 3200.0);
            QVERIFY(std::isinf(grid.section_end(1)));
        }

        void snaps_to_its_own_sections_grid(){
            const beat_grid grid = two_sections();

            QCOMPARE(grid.snap(1240, 1), 1000.0);
            QCOMPARE(grid.snap(1260, 1), 1500.0);
            QCOMPARE(grid.snap(1130, 4), 1125.0);
            QCOMPARE(grid.snap(3480, 1), 3500.0);    // 3200 + 300
            QCOMPARE(grid.snap(100, 1), 0.0);        // before the first red line
        }

        void snaps_to_the_next_red_line_when_it_is_nearer(){
            // The last beat of the first section is 3000; 3200 starts the next.
            const beat_grid grid = two_sections();

            QCOMPARE(grid.snap(3150, 1), 3200.0);
            QCOMPARE(grid.snap(3090, 1), 3000.0);
        }

        void steps_over_red_lines(){
            const beat_grid grid = two_sections();

            QCOMPARE(grid.next_tick(3000, 1, 1), 3200.0);    // not 3500 from the old grid
            QCOMPARE(grid.next_tick(3200, 1, 1), 3500.0);
            QCOMPARE(grid.next_tick(3200, -1, 1), 3000.0);
            QCOMPARE(grid.next_tick(3500, -1, 1), 3200.0);
            QCOMPARE(grid.next_tick(1000, -1, 2), 750.0);
        }

        void step_tolerance_skips_a_tick_it_is_on(){
            const beat_grid grid({{0, 1000.0 / 3, 4}});

            // 333 is beat 1, rounded.
            QCOMPARE(std::llround(grid.next_tick(333, 1, 1, 0.6)), 667LL);
            QCOMPARE(std::llround(grid.next_tick(333, -1, 1, 0.6)), 0LL);
        }

        void ticks_follow_bpm_changes(){
            const beat_grid grid = two_sections();

            QCOMPARE(times(grid.ticks(2000, 4200, 1)),
                    QList<double>({2000, 2500, 3000, 3200, 3500, 3800, 4100}));
        }

        void ticks_end_before_the_end_and_count_within_their_section(){
            const beat_grid grid = two_sections();
            const QList<grid_tick> ticks = grid.ticks(3000, 3500, 2);

            QCOMPARE(times(ticks), QList<double>({3000, 3200, 3350}));
            QCOMPARE(ticks.at(0).index, qint64(8));   // 1000 + 8 * 250
            QCOMPARE(ticks.at(1).index, qint64(0));
            QCOMPARE(ticks.at(2).index, qint64(1));
        }

        void ticks_before_the_first_red_line_count_back(){
            const QList<grid_tick> ticks = two_sections().ticks(0, 1001, 1);

            QCOMPARE(times(ticks), QList<double>({0, 500, 1000}));
            QCOMPARE(ticks.at(0).index, qint64(-2));
        }

        void an_empty_range_has_no_ticks(){
            QVERIFY(two_sections().ticks(2000, 2000, 1).isEmpty());
            QVERIFY(two_sections().ticks(3000, 1000, 1).isEmpty());
        }
};

COSBY_TEST(TestBeatGrid)

#include "test_beat_grid.moc"
