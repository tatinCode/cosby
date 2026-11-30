#include "project/beatmap_data.h"

QList<QColor> default_combo_colors(){
    return {QColor(255, 192, 0), QColor(0, 202, 0), QColor(18, 124, 255), QColor(242, 24, 57)};
}

beat_grid beatmap_data::grid() const{
    QList<timing_section> sections;

    for(const timing_point& point : timing_points){
        if(point.uninherited){
            sections.append(timing_section{point.time, point.beat_length, point.meter});
        }
    }

    return beat_grid(sections);
}
