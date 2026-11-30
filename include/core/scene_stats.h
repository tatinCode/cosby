#pragma once

#include "core/scene.h"

#include <QString>
#include <QStringList>
#include <QtGlobal>

#include <array>

// What a script run made, counted for the Timeline footer. No widget code.
struct scene_stats{
    int sprites{0};
    int commands{0};    // as written to the .osb: loops and triggers count their own, not repeats
    int samples{0};
    std::array<int, 5> sprites_per_layer{};     // indexed by layer_t
    qint64 osb_bytes{-1};                       // the exported .osb; -1 until known (see osb_size())

    bool is_empty() const { return sprites == 0 && samples == 0; }
};

// From this size on, the footer shows the .osb size as a warning: osu! takes
// noticeably longer to load the storyboard.
constexpr qint64 large_osb_bytes = 5LL * 1024 * 1024;

// Counts only; quick even for huge scenes.
scene_stats measure_scene(const scene& sc);

// The .osb's size in bytes (UTF-8). It writes the whole file, which takes
// seconds for huge scenes, so the app does it in the background.
qint64 osb_size(const scene& sc);

// Footer texts, longest first; the Timeline shows the longest that fits:
//   "1,204 sprites · 18,530 commands · 12 samples · .osb 2.1 MB"
//   "1,204 sprites · .osb 2.1 MB"
//   "1,204 sprites"
// Samples only appear when there are any, the .osb once its size is known.
// Empty for an empty scene.
QStringList scene_stats_texts(const scene_stats& stats);

// The footer's tooltip: run time, sprites per layer, commands, samples and
// the exact .osb size.
QString scene_stats_details(const scene_stats& stats, qint64 run_ms);
