#include "core/beat_grid.h"

#include <algorithm>
#include <cmath>
#include <limits>

beat_grid::beat_grid() : m_sections{timing_section{}} {}

beat_grid::beat_grid(QList<timing_section> sections){
    sections.removeIf([](const timing_section& s){
        return !(s.beat_length > 0.0) || !std::isfinite(s.beat_length) || !std::isfinite(s.time);
    });

    // Stable: of two red lines at the same time, the later one wins, as in osu!.
    std::stable_sort(sections.begin(), sections.end(), [](const timing_section& a, const timing_section& b){
        return a.time < b.time;
    });

    for(const timing_section& s : sections){
        if(!m_sections.isEmpty() && m_sections.constLast().time == s.time){
            m_sections.last() = s;
        }
        else{
            m_sections.append(s);
        }
    }

    for(timing_section& s : m_sections){
        s.meter = std::max(1, s.meter);
    }

    if(m_sections.isEmpty()){
        m_sections.append(timing_section{});
    }
}

qsizetype beat_grid::section_index_at(double time) const{
    // The last section starting at or before `time`; the first one before it.
    const auto after = std::upper_bound(m_sections.cbegin(), m_sections.cend(), time,
            [](double t, const timing_section& s){ return t < s.time; });

    return std::max<qsizetype>(0, (after - m_sections.cbegin()) - 1);
}

const timing_section& beat_grid::section_at(double time) const{
    return m_sections.at(section_index_at(time));
}

double beat_grid::section_end(qsizetype index) const{
    return index + 1 < m_sections.size() ? m_sections.at(index + 1).time
                                         : std::numeric_limits<double>::infinity();
}

double beat_grid::beat_length_at(double time) const{
    return section_at(time).beat_length;
}

double beat_grid::bpm_at(double time) const{
    return 60000.0 / beat_length_at(time);
}

double beat_grid::snap(double time, int divisor) const{
    const qsizetype i = section_index_at(time);
    const timing_section& s = m_sections.at(i);
    const double step = s.beat_length / std::max(1, divisor);

    const double nearest = s.time + std::round((time - s.time) / step) * step;
    const double end = section_end(i);

    // Past the end of the section the next red line is the tick.
    if(nearest >= end || std::abs(end - time) < std::abs(nearest - time)){
        return end;
    }

    return nearest;
}

double beat_grid::next_tick(double time, int direction, int divisor, double tolerance) const{
    divisor = std::max(1, divisor);
    tolerance = std::max(0.0, tolerance);

    if(direction >= 0){
        const double from = time + tolerance;
        const qsizetype i = section_index_at(from);
        const timing_section& s = m_sections.at(i);
        const double step = s.beat_length / divisor;

        const double next = s.time + (std::floor((from - s.time) / step) + 1.0) * step;
        return std::min(next, section_end(i));
    }

    const double from = time - tolerance;
    const qsizetype i = section_index_at(from);
    const timing_section& s = m_sections.at(i);
    const double step = s.beat_length / divisor;

    const double previous = s.time + (std::ceil((from - s.time) / step) - 1.0) * step;

    if(previous >= s.time || i == 0){
        return previous;
    }

    // Before this red line: the last tick of the section before it.
    const timing_section& before = m_sections.at(i - 1);
    const double before_step = before.beat_length / divisor;

    return before.time + (std::ceil((s.time - before.time) / before_step) - 1.0) * before_step;
}

QList<grid_tick> beat_grid::ticks(double from, double to, int divisor) const{
    QList<grid_tick> out;
    divisor = std::max(1, divisor);

    if(!(from < to)){
        return out;
    }

    // Ticks this close to the next red line are that red line.
    constexpr double same_time = 1e-6;

    for(qsizetype i = section_index_at(from); i < m_sections.size(); ++i){
        const timing_section& s = m_sections.at(i);

        if(i > 0 && s.time >= to){
            break;
        }

        const double step = s.beat_length / divisor;
        const double start = i == 0 ? from : std::max(from, s.time);
        const double end = std::min(to, section_end(i) - same_time);

        for(qint64 k = qint64(std::ceil((start - s.time) / step)); ; ++k){
            const double t = s.time + double(k) * step;

            if(t >= end){
                break;
            }

            out.append(grid_tick{t, k});
        }
    }

    return out;
}
