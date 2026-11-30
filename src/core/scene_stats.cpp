#include "core/scene_stats.h"
#include "core/osb_writer.h"

#include <QLocale>

namespace {
    // The app is in English; this keeps "1,204" the same on every system.
    const QLocale& english(){
        static const QLocale locale(QLocale::English, QLocale::UnitedStates);
        return locale;
    }

    QString count(qint64 n){
        return english().toString(n);
    }

    // "1 sprite", "1,204 sprites"
    QString counted(qint64 n, const QString& one, const QString& many){
        return QStringLiteral("%1 %2").arg(count(n), n == 1 ? one : many);
    }

    // "512 bytes", "840 KB", "2.1 MB" (1024-based, like file managers' "MB").
    QString data_size(qint64 bytes){
        return english().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
    }
}

scene_stats measure_scene(const scene& sc){
    scene_stats stats;
    stats.sprites = int(sc.sprites.size());
    stats.samples = int(sc.samples.size());

    for(const sprite& s : sc.sprites){
        ++stats.sprites_per_layer[size_t(s.layer)];
        stats.commands += int(s.cmds.size());

        for(const loop_group& loop : s.loops){
            stats.commands += int(loop.cmds.size());
        }
        for(const trigger_group& trigger : s.triggers){
            stats.commands += int(trigger.cmds.size());
        }
    }

    return stats;
}

qint64 osb_size(const scene& sc){
    return write_osb(sc).toUtf8().size();
}

QStringList scene_stats_texts(const scene_stats& stats){
    if(stats.is_empty()){
        return {};
    }

    const QString sprites = counted(stats.sprites, QStringLiteral("sprite"), QStringLiteral("sprites"));
    const QString separator = QStringLiteral(" · ");

    QStringList full{sprites, counted(stats.commands, QStringLiteral("command"), QStringLiteral("commands"))};

    if(stats.samples > 0){
        full.append(counted(stats.samples, QStringLiteral("sample"), QStringLiteral("samples")));
    }

    if(stats.osb_bytes < 0){
        return {full.join(separator), sprites};
    }

    const QString osb = QStringLiteral(".osb ") + data_size(stats.osb_bytes);
    full.append(osb);

    return {full.join(separator), sprites + separator + osb, sprites};
}

QString scene_stats_details(const scene_stats& stats, qint64 run_ms){
    QStringList lines{QStringLiteral("Script ran in %1 ms").arg(count(run_ms))};

    // osu!'s layer order, only the layers in use.
    QStringList layers;

    for(layer_t layer : {layer_t::background, layer_t::fail, layer_t::pass,
                         layer_t::foreground, layer_t::overlay}){
        const int n = stats.sprites_per_layer[size_t(layer)];

        if(n > 0){
            layers.append(QStringLiteral("%1 %2").arg(osb_layer_name(layer), count(n)));
        }
    }

    QString sprites = QStringLiteral("Sprites: %1").arg(count(stats.sprites));

    if(!layers.isEmpty()){
        sprites += QStringLiteral(" (%1)").arg(layers.join(QStringLiteral(", ")));
    }

    lines.append(sprites);
    lines.append(QStringLiteral("Commands: %1").arg(count(stats.commands)));
    lines.append(QStringLiteral("Samples: %1").arg(count(stats.samples)));
    if(stats.osb_bytes < 0){
        lines.append(QStringLiteral(".osb: working out the size..."));
    }
    else{
        lines.append(QStringLiteral(".osb: %1 (%2)").arg(data_size(stats.osb_bytes),
                counted(stats.osb_bytes, QStringLiteral("byte"), QStringLiteral("bytes"))));
    }

    if(stats.osb_bytes >= large_osb_bytes){
        lines.append(QStringLiteral("That's a large storyboard: osu! takes longer to load it."));
    }

    return lines.join('\n');
}
