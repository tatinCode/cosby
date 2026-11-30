#include "project/osu_parser.h"

#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QStringList>
#include <QTextStream>

#include <algorithm>
#include <cmath>
#include <optional>

namespace{
    QString unquote_osu_value(QString value){
        value = value.trimmed();

        if(value.size() >= 2 && value.front() == '"' && value.back() == '"'){
            value = value.mid(1, value.size() - 2);
        }

        return value;
    }

    QStringList split_osu_value(const QString& value){
        QStringList parts;
        QString current;
        bool in_quotes = false;

        for(const QChar& ch : value){
            if(ch == '"'){
                in_quotes = !in_quotes;
                current += ch;
                continue;
            }

            if(ch == ',' && !in_quotes){
                parts.push_back(current.trimmed());
                current.clear();
                continue;
            }
            
            current += ch;
        }

        parts.push_back(current.trimmed());

        return parts;
    }

    // parts[index] as a finite number, or `fallback`.
    double number_at(const QStringList& parts, qsizetype index, double fallback){
        if(index >= parts.size()){
            return fallback;
        }

        bool ok = false;
        const double value = parts.at(index).toDouble(&ok);

        return ok && std::isfinite(value) ? value : fallback;
    }

    int integer_at(const QStringList& parts, qsizetype index, int fallback){
        const double value = number_at(parts, index, fallback);

        return std::abs(value) < 2e9 ? int(value) : fallback;
    }

    struct key_value {
        QString key;
        QString value;
    };

    // "Key: value" (or "Key:value"); an empty key when there's no colon.
    key_value split_key_value(const QString& line){
        const qsizetype colon = line.indexOf(':');

        if(colon < 0){
            return {};
        }

        return {line.left(colon).trimmed(), line.mid(colon + 1).trimmed()};
    }

    // A [TimingPoints] line, with the red line's values still to be filled
    // in for green lines.
    std::optional<timing_point> read_timing_point(const QStringList& parts){
        if(parts.size() < 2){
            return std::nullopt;
        }

        timing_point point;
        point.time = number_at(parts, 0, NAN);
        const double beat_length = number_at(parts, 1, NAN);

        if(!std::isfinite(point.time) || !std::isfinite(beat_length)){
            return std::nullopt;
        }

        // Old files have no flag: green lines are the negative ones.
        point.uninherited = parts.size() >= 7 ? integer_at(parts, 6, 1) == 1 : beat_length > 0.0;

        if(point.uninherited){
            if(beat_length <= 0.0){
                return std::nullopt;
            }

            point.beat_length = beat_length;
            point.meter = std::max(1, integer_at(parts, 2, 4));
        }
        else{
            // -100 is 1x, -50 is 2x; osu! keeps it between 0.1x and 10x.
            point.slider_velocity = beat_length < 0.0 ? std::clamp(-100.0 / beat_length, 0.1, 10.0) : 1.0;
        }

        point.sample_set = std::clamp(integer_at(parts, 3, 0), 0, 3);
        point.sample_index = std::max(0, integer_at(parts, 4, 0));
        point.volume = std::clamp(integer_at(parts, 5, 100), 0, 100);
        point.kiai = (integer_at(parts, 7, 0) & 1) != 0;

        return point;
    }

    // Fills in green lines' beat length and meter from the red line in
    // effect (the first one for lines before it).
    void apply_red_lines(QList<timing_point>& points){
        const auto first_red = std::find_if(points.cbegin(), points.cend(),
                [](const timing_point& p){ return p.uninherited; });

        timing_point red = first_red != points.cend() ? *first_red : timing_point{};

        for(timing_point& point : points){
            if(point.uninherited){
                red = point;
            }
            else{
                point.beat_length = red.beat_length;
                point.meter = red.meter;
            }
        }
    }

    // Kiai from the timing points: on at a point with kiai, off at the next
    // without. A map that ends in kiai ends it at `last_time`.
    QList<time_range> kiai_ranges(const QList<timing_point>& points, double last_time){
        QList<time_range> out;
        bool on = false;
        double start = 0.0;

        for(const timing_point& point : points){
            if(point.kiai && !on){
                on = true;
                start = point.time;
            }
            else if(!point.kiai && on){
                on = false;

                if(point.time > start){
                    out.append({start, point.time});
                }
            }
        }

        if(on){
            out.append({start, std::max(start, last_time)});
        }

        return out;
    }

    // The timing point in effect at `time`: the last one at or before it.
    const timing_point* point_at(const QList<timing_point>& points, double time){
        const auto after = std::upper_bound(points.cbegin(), points.cend(), time,
                [](double t, const timing_point& p){ return t < p.time; });

        return after == points.cbegin() ? nullptr : &*(after - 1);
    }

    std::optional<hit_object> read_hit_object(const QStringList& parts){
        if(parts.size() < 4){
            return std::nullopt;
        }

        hit_object object;
        object.x = number_at(parts, 0, NAN);
        object.y = number_at(parts, 1, NAN);
        object.time = number_at(parts, 2, NAN);

        const int type = integer_at(parts, 3, 0);

        if(!std::isfinite(object.x) || !std::isfinite(object.y) || !std::isfinite(object.time)){
            return std::nullopt;
        }

        object.hit_sound = integer_at(parts, 4, 0) & 0b1110;
        object.new_combo = (type & 4) != 0;
        object.end_time = object.time;

        if(type & 2){
            object.kind = hit_object_kind::slider;
            object.slides = std::max(1, integer_at(parts, 6, 1));
            object.length = std::max(0.0, number_at(parts, 7, 0.0));
        }
        else if(type & 8){
            object.kind = hit_object_kind::spinner;
            object.end_time = std::max(object.time, number_at(parts, 5, object.time));
        }
        else if(type & 128){
            // "endTime:hitSample"
            object.kind = hit_object_kind::hold;
            const QStringList end = parts.value(5).split(':');
            object.end_time = std::max(object.time, number_at(end, 0, object.time));
        }

        return object;
    }

    // Slider end times, from their length and the speed at their start.
    void apply_slider_lengths(beatmap_data& data){
        const beat_grid grid = data.grid();

        for(hit_object& object : data.hit_objects){
            if(object.kind != hit_object_kind::slider){
                continue;
            }

            const timing_point* point = point_at(data.timing_points, object.time);
            const double velocity_multiplier = point && !point->uninherited ? point->slider_velocity : 1.0;

            // osu! pixels per beat, and so per ms.
            const double per_beat = data.slider_multiplier * 100.0 * velocity_multiplier;
            const double per_ms = per_beat / grid.beat_length_at(object.time);

            if(per_ms > 0.0){
                object.end_time = object.time + std::round(object.length * object.slides / per_ms);
            }
        }
    }

    // A hit object as read, with the colours its new combo skips.
    struct read_object {
        hit_object object;
        int color_skip = 0;
    };

    /**
     * Combos as osu! counts them: the first object, any marked new combo,
     * spinners and the object after a spinner start one. A new combo moves
     * on one colour, plus the ones the file says to skip.
     */
    void apply_combos(beatmap_data& data, const QList<read_object>& objects){
        const QList<QColor>& colors = data.combo_colors;

        int combo = -1;
        int color = -1;
        int number = 0;
        bool after_spinner = false;

        for(const read_object& read : objects){
            hit_object object = read.object;
            const bool spinner = object.kind == hit_object_kind::spinner;

            object.new_combo = combo < 0 || object.new_combo || spinner || after_spinner;

            if(object.new_combo){
                ++combo;
                color += 1 + read.color_skip;
                number = 0;
            }

            object.combo = combo;
            object.combo_number = ++number;
            object.combo_color = colors.at(color % colors.size());

            after_spinner = spinner;
            data.hit_objects.append(object);
        }
    }
}

BeatmapImportInfo parse_beatmap_metadata(const QString& osu_file_path){
    BeatmapImportInfo info;

    info.osu_file_path = osu_file_path;
    info.beatmap_folder = QFileInfo(osu_file_path).absolutePath();

    beatmap_data& data = info.beatmap;

    QFile f(osu_file_path);

    if(!f.open(QIODevice::ReadOnly | QIODevice::Text)){
        return info;
    }

    QString section;
    QTextStream ts(&f);

    bool has_ar = false;
    QMap<int, QColor> combo_colors;     // Combo1, Combo2, ... in number order
    QList<read_object> objects;

    while(!ts.atEnd()){
        QString line = ts.readLine().trimmed();

        if(line.startsWith(QChar(0xfeff))){
            line.remove(0, 1);
        }

        if(line.isEmpty() || line.startsWith("//")){
            continue;
        }

        if(line.startsWith("[") && line.endsWith("]")){
            section = line;
            continue;
        }

        if(section == "[General]"){
            const auto [key, value] = split_key_value(line);

            if(key == "AudioFilename"){
                info.audio_file = value;
            }
            else if(key == "PreviewTime"){
                data.preview_time = number_at({value}, 0, -1.0);
            }
            else if(key == "Mode"){
                data.mode = std::clamp(integer_at({value}, 0, 0), 0, 3);
            }

            continue;
        }

        if(section == "[Editor]"){
            const auto [key, value] = split_key_value(line);

            if(key == "Bookmarks"){
                const QStringList times = value.split(',', Qt::SkipEmptyParts);

                for(qsizetype i = 0; i < times.size(); ++i){
                    const double time = number_at(times, i, NAN);

                    if(std::isfinite(time)){
                        data.bookmarks.append(time);
                    }
                }

                std::sort(data.bookmarks.begin(), data.bookmarks.end());
            }

            continue;
        }

        if(section == "[Metadata]"){
            const auto [key, value] = split_key_value(line);

            if(key == "Title")              data.title = value;
            else if(key == "TitleUnicode")  data.title_unicode = value;
            else if(key == "Artist")        data.artist = value;
            else if(key == "ArtistUnicode") data.artist_unicode = value;
            else if(key == "Creator")       data.creator = value;
            else if(key == "Version")       data.version = value;
            else if(key == "Source")        data.source = value;
            else if(key == "Tags")          data.tags = value.split(' ', Qt::SkipEmptyParts);

            continue;
        }

        if(section == "[Difficulty]"){
            const auto [key, value] = split_key_value(line);
            const QStringList number{value};

            if(key == "HPDrainRate")            data.hp = number_at(number, 0, data.hp);
            else if(key == "CircleSize")        data.cs = number_at(number, 0, data.cs);
            else if(key == "OverallDifficulty") data.od = number_at(number, 0, data.od);
            else if(key == "SliderTickRate")    data.slider_tick_rate = number_at(number, 0, data.slider_tick_rate);
            else if(key == "SliderMultiplier"){
                const double multiplier = number_at(number, 0, data.slider_multiplier);
                data.slider_multiplier = multiplier > 0.0 ? multiplier : data.slider_multiplier;
            }
            else if(key == "ApproachRate"){
                data.ar = number_at(number, 0, data.ar);
                has_ar = true;
            }

            continue;
        }

        if(section == "[Colours]"){
            const auto [key, value] = split_key_value(line);

            if(key.startsWith("Combo")){
                bool ok = false;
                const int index = key.mid(5).toInt(&ok);
                const QStringList rgb = value.split(',');

                if(ok && rgb.size() >= 3){
                    const auto channel = [&](int i){ return std::clamp(integer_at(rgb, i, 255), 0, 255); };
                    combo_colors.insert(index, QColor(channel(0), channel(1), channel(2)));
                }
            }

            continue;
        }

        if(section == "[Events]"){
            const QStringList parts = split_osu_value(line);
            const QString event_type = parts.at(0).trimmed();

            if(parts.size() >= 3 && info.background_file.isEmpty() &&
                    (event_type == "0" || event_type.compare("Background", Qt::CaseInsensitive) == 0)){
                info.background_file = unquote_osu_value(parts[2]);
            }
            else if(parts.size() >= 3 &&
                    (event_type == "2" || event_type.compare("Break", Qt::CaseInsensitive) == 0)){
                const double start = number_at(parts, 1, NAN);
                const double end = number_at(parts, 2, NAN);

                if(std::isfinite(start) && std::isfinite(end) && end > start){
                    data.breaks.append({start, end});
                }
            }

            continue;
        }

        if(section == "[TimingPoints]"){
            if(const auto point = read_timing_point(split_osu_value(line))){
                data.timing_points.append(*point);
            }

            continue;
        }

        if(section == "[HitObjects]"){
            const QStringList parts = split_osu_value(line);

            if(const auto object = read_hit_object(parts)){
                // Bits 4-6 of the type, only used with the new combo bit.
                const int skip = object->new_combo ? (integer_at(parts, 3, 0) >> 4) & 7 : 0;
                objects.append({*object, skip});
            }

            continue;
        }
    }

    if(!has_ar){
        data.ar = data.od;
    }

    if(!combo_colors.isEmpty()){
        data.combo_colors = combo_colors.values();
    }

    // Files are sorted already; ties keep their order, as osu! reads them.
    std::stable_sort(data.timing_points.begin(), data.timing_points.end(),
            [](const timing_point& a, const timing_point& b){ return a.time < b.time; });
    apply_red_lines(data.timing_points);

    std::stable_sort(data.breaks.begin(), data.breaks.end(),
            [](const time_range& a, const time_range& b){ return a.start < b.start; });

    std::stable_sort(objects.begin(), objects.end(),
            [](const read_object& a, const read_object& b){ return a.object.time < b.object.time; });
    apply_combos(data, objects);
    apply_slider_lengths(data);

    double last_time = 0.0;
    for(const hit_object& object : data.hit_objects){
        last_time = std::max(last_time, object.end_time);
    }
    data.kiai = kiai_ranges(data.timing_points, last_time);

    // The grid starts at the first red line, as the timeline always had it.
    const beat_grid grid = data.grid();
    if(std::any_of(data.timing_points.cbegin(), data.timing_points.cend(),
                [](const timing_point& p){ return p.uninherited; })){
        info.bpm = 60000.0 / grid.sections().constFirst().beat_length;
        info.beat_offset_ms = grid.sections().constFirst().time;
    }

    return info;
}
