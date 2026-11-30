#include "scripting/js_beatmap.h"

#include "scripting/js_options.h"

#include <QJSEngine>

#include <cmath>

namespace {
    // More ticks than any song has; beyond it a range is a mistake (Infinity, say).
    constexpr qsizetype max_beats = 1'000'000;

    constexpr int max_divisor = 64;

    // 134 rather than 133.99999999999991 from a 447.761194029851 ms beat.
    double bpm_of(double beat_length){
        return std::round(60000.0 / beat_length * 1e6) / 1e6;
    }

    QString mode_name(int mode){
        switch(mode){
            case 1:  return QStringLiteral("taiko");
            case 2:  return QStringLiteral("catch");
            case 3:  return QStringLiteral("mania");
            default: return QStringLiteral("osu");
        }
    }

    QString sample_set_name(int set){
        switch(set){
            case 1:  return QStringLiteral("Normal");
            case 2:  return QStringLiteral("Soft");
            case 3:  return QStringLiteral("Drum");
            default: return QStringLiteral("Default");
        }
    }

    QString kind_name(hit_object_kind kind){
        switch(kind){
            case hit_object_kind::slider:  return QStringLiteral("slider");
            case hit_object_kind::spinner: return QStringLiteral("spinner");
            case hit_object_kind::hold:    return QStringLiteral("hold");
            default:                       return QStringLiteral("circle");
        }
    }
}

js_beatmap::js_beatmap(QJSEngine* eng, const beatmap_data& data, QObject* parent)
    : QObject(parent), m_eng(eng), m_data(data), m_grid(data.grid()) {}

QJSValue js_beatmap::data() const{
    QJSEngine& eng = *m_eng;

    const auto strings = [&](const QStringList& list){
        QJSValue array = eng.newArray(list.size());
        for(qsizetype i = 0; i < list.size(); ++i){
            array.setProperty(quint32(i), list.at(i));
        }
        return array;
    };

    const auto rgb = [&](const QColor& color){
        QJSValue array = eng.newArray(3);
        array.setProperty(0, color.red());
        array.setProperty(1, color.green());
        array.setProperty(2, color.blue());
        return array;
    };

    const auto ranges = [&](const QList<time_range>& list){
        QJSValue array = eng.newArray(list.size());
        for(qsizetype i = 0; i < list.size(); ++i){
            QJSValue range = eng.newObject();
            range.setProperty("startTime", list.at(i).start);
            range.setProperty("endTime", list.at(i).end);
            array.setProperty(quint32(i), range);
        }
        return array;
    };

    QJSValue out = eng.newObject();
    out.setProperty("title", m_data.title);
    out.setProperty("titleUnicode", m_data.title_unicode);
    out.setProperty("artist", m_data.artist);
    out.setProperty("artistUnicode", m_data.artist_unicode);
    out.setProperty("creator", m_data.creator);
    out.setProperty("version", m_data.version);
    out.setProperty("source", m_data.source);
    out.setProperty("tags", strings(m_data.tags));
    out.setProperty("mode", mode_name(m_data.mode));
    out.setProperty("previewTime", m_data.preview_time);

    QJSValue difficulty = eng.newObject();
    difficulty.setProperty("hp", m_data.hp);
    difficulty.setProperty("cs", m_data.cs);
    difficulty.setProperty("od", m_data.od);
    difficulty.setProperty("ar", m_data.ar);
    difficulty.setProperty("sliderMultiplier", m_data.slider_multiplier);
    difficulty.setProperty("sliderTickRate", m_data.slider_tick_rate);
    out.setProperty("difficulty", difficulty);

    QJSValue bookmarks = eng.newArray(m_data.bookmarks.size());
    for(qsizetype i = 0; i < m_data.bookmarks.size(); ++i){
        bookmarks.setProperty(quint32(i), m_data.bookmarks.at(i));
    }
    out.setProperty("bookmarks", bookmarks);

    QJSValue points = eng.newArray(m_data.timing_points.size());
    for(qsizetype i = 0; i < m_data.timing_points.size(); ++i){
        const timing_point& p = m_data.timing_points.at(i);
        QJSValue point = eng.newObject();

        point.setProperty("time", p.time);
        point.setProperty("uninherited", p.uninherited);
        point.setProperty("beatLength", p.beat_length);
        point.setProperty("bpm", bpm_of(p.beat_length));
        point.setProperty("meter", p.meter);
        point.setProperty("sliderVelocity", p.slider_velocity);
        point.setProperty("sampleSet", sample_set_name(p.sample_set));
        point.setProperty("sampleIndex", p.sample_index);
        point.setProperty("volume", p.volume);
        point.setProperty("kiai", p.kiai);

        points.setProperty(quint32(i), point);
    }
    out.setProperty("timingPoints", points);

    QJSValue objects = eng.newArray(m_data.hit_objects.size());
    for(qsizetype i = 0; i < m_data.hit_objects.size(); ++i){
        const hit_object& h = m_data.hit_objects.at(i);
        QJSValue object = eng.newObject();

        object.setProperty("time", h.time);
        object.setProperty("endTime", h.end_time);
        object.setProperty("x", h.x);
        object.setProperty("y", h.y);
        object.setProperty("kind", kind_name(h.kind));
        object.setProperty("newCombo", h.new_combo);
        object.setProperty("combo", h.combo);
        object.setProperty("comboNumber", h.combo_number);
        object.setProperty("comboColor", rgb(h.combo_color));

        QJSValue sound = eng.newObject();
        sound.setProperty("whistle", (h.hit_sound & 2) != 0);
        sound.setProperty("finish", (h.hit_sound & 4) != 0);
        sound.setProperty("clap", (h.hit_sound & 8) != 0);
        object.setProperty("hitSound", sound);

        if(h.kind == hit_object_kind::slider){
            object.setProperty("slides", h.slides);
            object.setProperty("length", h.length);
        }

        objects.setProperty(quint32(i), object);
    }
    out.setProperty("hitObjects", objects);

    QJSValue colors = eng.newArray(m_data.combo_colors.size());
    for(qsizetype i = 0; i < m_data.combo_colors.size(); ++i){
        colors.setProperty(quint32(i), rgb(m_data.combo_colors.at(i)));
    }
    out.setProperty("comboColors", colors);

    out.setProperty("breaks", ranges(m_data.breaks));
    out.setProperty("kiai", ranges(m_data.kiai));

    return out;
}

QJSValue js_beatmap::fail(const QString& message){
    m_eng->throwError(QJSValue::TypeError, message);
    return QJSValue();
}

int js_beatmap::read_divisor(const QJSValue& value, const QString& where){
    js_args a(where);
    const double divisor = a.number(value, "divisor");

    if(a.ok() && (divisor != std::trunc(divisor) || divisor < 1 || divisor > max_divisor)){
        a.fail(QStringLiteral("divisor must be a whole number from 1 to %1, like 1 for beats or 4 for quarters (got %2)")
                .arg(max_divisor).arg(js_args::describe(value)));
    }

    if(!a.ok()){
        fail(a.error());
        return 0;
    }

    return int(divisor);
}

QJSValue js_beatmap::bpmAt(const QJSValue& time){
    js_args a(QStringLiteral("Beatmap.bpmAt(time)"));
    const double t = a.number(time, "time");

    return a.ok() ? QJSValue(bpm_of(m_grid.beat_length_at(t))) : fail(a.error());
}

QJSValue js_beatmap::beatLengthAt(const QJSValue& time){
    js_args a(QStringLiteral("Beatmap.beatLengthAt(time)"));
    const double t = a.number(time, "time");

    return a.ok() ? QJSValue(m_grid.beat_length_at(t)) : fail(a.error());
}

QJSValue js_beatmap::snap(const QJSValue& time, const QJSValue& divisor){
    const QString where = QStringLiteral("Beatmap.snap(time, divisor)");

    js_args a(where);
    const double t = a.number(time, "time");

    if(!a.ok()){
        return fail(a.error());
    }

    const int d = read_divisor(divisor, where);

    return d ? QJSValue(double(std::llround(m_grid.snap(t, d)))) : QJSValue();
}

QJSValue js_beatmap::beats(const QJSValue& start, const QJSValue& end, const QJSValue& divisor){
    const QString where = QStringLiteral("Beatmap.beats(startTime, endTime, divisor)");

    js_args a(where);
    const double from = a.number(start, "startTime");
    const double to = a.number(end, "endTime");

    if(!a.ok()){
        return fail(a.error());
    }

    const int d = read_divisor(divisor, where);

    if(!d){
        return QJSValue();
    }

    // Rough count first, so a huge range fails before it's built.
    const double rough = (to - from) / (m_grid.beat_length_at(from) / d);
    if(rough > max_beats){
        return fail(QStringLiteral("%1: that's more than %2 ticks; is the range right?").arg(where).arg(max_beats));
    }

    const QList<grid_tick> ticks = m_grid.ticks(from, to, d);

    if(ticks.size() > max_beats){
        return fail(QStringLiteral("%1: that's more than %2 ticks; is the range right?").arg(where).arg(max_beats));
    }

    QJSValue out = m_eng->newArray();
    quint32 count = 0;
    double last = NAN;

    for(const grid_tick& tick : ticks){
        // Whole ms; ticks closer than that (very fine grids) are one.
        const double t = double(std::llround(tick.time));

        if(t != last){
            out.setProperty(count++, t);
            last = t;
        }
    }

    return out;
}
