#pragma once

#include <QList>
#include <QtGlobal>

// One red line of a beatmap: from `time` on, beats are `beat_length` ms
// apart and `meter` beats make a measure.
struct timing_section {
    double time = 0.0;
    double beat_length = 60000.0 / 180.0;
    int meter = 4;
};

// A grid tick: its time and its number within its section (0 on the red
// line, counting in ticks of the grid's division; negative before the
// first red line).
struct grid_tick {
    double time = 0.0;
    qint64 index = 0;
};

/**
 * The beat grid of a beatmap, as in the osu! editor: every red line starts
 * its own grid, which runs until the next one. The first section also runs
 * backwards, to before the first red line.
 *
 * Without red lines it's 180 BPM from 0 ms, like a new beatmap in osu!.
 *
 * `divisor` splits each beat (1 beats, 2 halves, 4 quarters, ...); values
 * under 1 count as 1. Times are exact; callers round them as they need.
 */
class beat_grid {
    public:
        beat_grid();

        // Sorted by time; sections without a positive beat length are dropped.
        explicit beat_grid(QList<timing_section> sections);

        // Never empty.
        const QList<timing_section>& sections() const { return m_sections; }

        // The section in effect at `time`.
        qsizetype section_index_at(double time) const;
        const timing_section& section_at(double time) const;

        // Where section `index` ends: the next red line, or infinity.
        double section_end(qsizetype index) const;

        double beat_length_at(double time) const;
        double bpm_at(double time) const;

        // The nearest tick to `time`.
        double snap(double time, int divisor) const;

        // The first tick after (direction > 0) or before (direction < 0) `time`;
        // ticks within `tolerance` ms of it count as on it, so they're skipped.
        double next_tick(double time, int direction, int divisor, double tolerance = 0.0) const;

        // Every tick from `from` up to, not including, `to`.
        QList<grid_tick> ticks(double from, double to, int divisor) const;

        friend bool operator==(const beat_grid& a, const beat_grid& b);

    private:
        QList<timing_section> m_sections;
};

inline bool operator==(const timing_section& a, const timing_section& b){
    return a.time == b.time && a.beat_length == b.beat_length && a.meter == b.meter;
}

inline bool operator==(const beat_grid& a, const beat_grid& b){
    return a.m_sections == b.m_sections;
}
