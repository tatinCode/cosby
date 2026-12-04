#pragma once

#include "core/scene.h"

#include <QString>

// Something a run did that works, but likely not as meant (e.g. letters
// a font doesn't have). The run still succeeds.
struct script_warning {
    QString message;
    source_location where;      // the script line it's about; unknown for preload code
};
