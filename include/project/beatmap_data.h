#pragma once

#include "core/beat_grid.h"

#include <QColor>
#include <QList>
#include <QString>
#include <QStringList>

// What a .osu file says, for scripts and the timeline. Times are in ms.

// osu!'s default skin combo colours, used when a beatmap has none.
QList<QColor> default_combo_colors();

// A line of [TimingPoints]. Values osu! takes from the red line in effect
// (beat length, meter) are filled in for green lines too.
struct timing_point {
    double time = 0.0;
    bool uninherited = true;            // a red line
    double beat_length = 60000.0 / 180.0;
    int meter = 4;
    double slider_velocity = 1.0;       // green lines' multiplier; 1 on red lines
    int sample_set = 0;                 // 0 default, 1 normal, 2 soft, 3 drum
    int sample_index = 0;
    int volume = 100;
    bool kiai = false;
};

enum class hit_object_kind { circle, slider, spinner, hold };

struct hit_object {
    double time = 0.0;
    double end_time = 0.0;              // `time` for circles
    double x = 0.0;
    double y = 0.0;
    hit_object_kind kind = hit_object_kind::circle;

    bool new_combo = false;             // starts a combo (also the first object, and around spinners)
    int combo = 0;                      // which combo, from 0
    int combo_number = 1;               // the number on the circle, from 1
    QColor combo_color;

    int hit_sound = 0;                  // bits: 2 whistle, 4 finish, 8 clap

    // Sliders only.
    int slides = 0;
    double length = 0.0;                // in osu! pixels
};

struct time_range {
    double start = 0.0;
    double end = 0.0;
};

struct beatmap_data {
    QString title;
    QString title_unicode;
    QString artist;
    QString artist_unicode;
    QString creator;
    QString version;                    // the difficulty name
    QString source;
    QStringList tags;

    int mode = 0;                       // 0 osu!, 1 taiko, 2 catch, 3 mania
    double preview_time = -1.0;         // -1 when unset

    double hp = 5.0;
    double cs = 5.0;
    double od = 5.0;
    double ar = 5.0;                    // OD when the file has none, as in osu!
    double slider_multiplier = 1.4;
    double slider_tick_rate = 1.0;

    QList<double> bookmarks;
    QList<timing_point> timing_points;  // as in the file, sorted by time
    QList<hit_object> hit_objects;      // sorted by time
    QList<QColor> combo_colors = default_combo_colors();    // the beatmap's, or the default skin's
    QList<time_range> breaks;
    QList<time_range> kiai;             // from the timing points

    // The red lines' grid; 180 BPM from 0 ms without any.
    beat_grid grid() const;
};
