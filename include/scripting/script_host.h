#pragma once

#include "core/scene.h"
#include "scripting/script_warning.h"
#include "project/beatmap_data.h"

#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>

#include <memory>
#include <optional>

class QJSEngine;
class QJSValue;
class js_bridge;

struct script_error {
    QString message;
    source_location where;      // the file is empty and the line 0 when unknown
    int column = 0;             // 1-based, 0 when unknown (only syntax errors have one)
    bool in_preload = false;    // true when the error is in preload_source
};

// What a run reads: the script files in `folder`, with `texts` (the editor
// text of files that have unsaved changes) used instead of what's on disk.
struct script_sources {
    QString folder;                         // may be empty: then only `texts` exist
    QString start_file = QStringLiteral("main.js");     // relative to `folder`
    QHash<QString, QString> texts;          // relative path ("fx/stars.js") -> text

    // The global `Beatmap`; without a project, an empty one at 180 BPM.
    beatmap_data beatmap;

    // Text sprites: their images are written to `generated_folder` (none
    // are when it's empty), and font files are looked up in `asset_folders`.
    QString generated_folder;
    QStringList asset_folders;
};

class script_host : public QObject{
    Q_OBJECT
        
    public:
        explicit script_host(QObject* parent = nullptr);
        ~script_host() override;

        /**
         * Runs the start file as a JavaScript module (so in strict mode, and
         * `import`/`export` work between the files) into a fresh scene, and
         * returns the error, if any.
         *
         * Each run uses a new engine and a temporary copy of the files, so
         * edits always take effect and nothing is left over from the last
         * run. Errors and sprite locations name files relative to `folder`.
         * `preload_source` runs first, as a classic script.
         */
        std::optional<script_error> evaluate(const script_sources& sources, const QString& preload_source = QString());

        // `source` as the only file, main.js.
        std::optional<script_error> evaluate(const QString& source, const QString& preload_source = QString());

        scene& current_scene() {
            return sc_;
        }

        // What the last run warned about (see script_warning.h).
        const QList<script_warning>& warnings() const;

    signals:
        // Text from print() / console.* in the script.
        void output(const QString& text);

    private:
        std::unique_ptr<QJSEngine> eng_;
        scene sc_;
        js_bridge* bridge_{};

        // A new engine with print(), console and SceneApi.
        void reset_engine();

        // The global `Beatmap`: `data`'s values, its helpers, all frozen.
        void install_beatmap(const beatmap_data& data);

        // `error` from importing the start file, with files relative to
        // `module_folder` (the temporary copy).
        script_error module_error(const QJSValue& error, const QString& module_folder) const;
};
