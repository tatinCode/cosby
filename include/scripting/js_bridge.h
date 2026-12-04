#pragma once

#include "core/scene.h"
#include "core/text_image.h"
#include "scripting/js_sprite_proxy.h"
#include "scripting/script_warning.h"

#include <QObject>
#include <QJSEngine>

#include <QHash>
#include <QList>
#include <QPair>
#include <QStringList>

#include <optional>

class js_options;

class NativeConsole : public QObject{
    Q_OBJECT

    public:
        using QObject::QObject;
        
        Q_INVOKABLE void print(const QString& s){
            qInfo().noquote() << s;
            emit printed(s);
        }

    signals:
        void printed(const QString& text);
};


class js_bridge : public QObject{
    Q_OBJECT

    public:
        js_bridge(QJSEngine* eng, scene* sc, QObject* parent = nullptr);

        // Clears the scene for a new run.
        // `module_folder` is where the run's module files are, so script
        // locations can be stored relative to it (see source_file()).
        //
        // Text sprites' images are written to `generated_folder` (none are
        // when it's empty), and font files are looked up in `font_folders`.
        void begin_run(const QString& module_folder = QString(), const QString& generated_folder = QString(),
                const QStringList& font_folders = QStringList());

        // The file of a module URL ("file:///tmp/x/fx/stars.js#module")
        // relative to the run's module folder ("fx/stars.js"); empty for
        // anything else, e.g. "<preload>" or a file outside the folder.
        QString source_file(const QString& url) const;

        // nullptr when index is out of range.
        ::sprite* sprite_for(qsizetype index);

        // What the run warned about, in order, each once per script line.
        const QList<script_warning>& warnings() const { return warnings_; }

        // Called by the JS SceneApi wrapper (see script_host.cpp), which adds the
        // module URL and line of the call. Proxies are returned without a
        // parent, so the JS garbage collector owns them.
        //
        // Every argument but the location arrives as a raw JS value and is
        // checked here, so a mistake is an error instead of a silent 0 or
        // "undefined" path.
        Q_INVOKABLE QObject* add_sprite(const QJSValue& path, const QJSValue& layer, const QJSValue& origin,
                const QJSValue& x, const QJSValue& y, const QString& source_url = QString(), int source_line = 0);

        Q_INVOKABLE QObject* sprite(const QJSValue& path, const QJSValue& opts,
                const QString& source_url = QString(), int source_line = 0);

        // Like sprite(), plus opts.frameCount, opts.frameDelay (ms) and
        // opts.loopType ("LoopForever" or "LoopOnce").
        Q_INVOKABLE QObject* animation(const QJSValue& path, const QJSValue& opts,
                const QString& source_url = QString(), int source_line = 0);

        // A text drawn into an image (see text_image.h), as a sprite. Options:
        // sprite()'s, plus the text's look: font, size, color, bold, italic,
        // outline, shadow, letterSpacing and align.
        Q_INVOKABLE QObject* text(const QJSValue& text, const QJSValue& opts,
                const QString& source_url = QString(), int source_line = 0);

        // An array with a sprite per letter of the text, each centred on
        // where text() would show it; spaces are left out. text()'s options;
        // origin and position place the whole text.
        Q_INVOKABLE QJSValue letters(const QJSValue& text, const QJSValue& opts,
                const QString& source_url = QString(), int source_line = 0);

        // A sound at `time`; opts.layer (not Overlay) and opts.volume (0-100).
        Q_INVOKABLE void sample(const QJSValue& time, const QJSValue& path, const QJSValue& opts,
                const QString& source_url = QString(), int source_line = 0);

    private:
        QJSEngine* eng_;
        scene* sc_;
        QString module_folder_;
        QString generated_folder_;
        QStringList font_folders_;
        QStringList installed_fonts_;       // filled once per run, when a text names one
        QList<script_warning> warnings_;

        // Missing characters, per script line, font and kind: a call in a
        // loop adds to one warning rather than giving one per pass.
        struct font_warning {
            qsizetype index = 0;            // in warnings_
            QStringList characters;
            QStringList families;           // drawn in instead; empty for boxes
        };
        QHash<QString, font_warning> font_warnings_;

        // Where a sprite goes, from sprite()'s options.
        struct placement{
            QString layer;
            QString origin;
            double x{0.0};
            double y{0.0};
            QString name;
        };

        // What text() and letters() draw.
        struct text_request{
            QString text;
            text_style style;
            QString font;               // as the script names it; empty: the default font
            QString font_identity;      // see text_style_key()
        };

        source_location located(const QString& source_url, int source_line) const;

        // nullopt (and a JS TypeError naming the closest match) for an
        // unknown name.
        std::optional<layer_t> to_layer(const QString& s);
        std::optional<origin_t> to_origin(const QString& s);

        // Adds a sprite whose arguments are already checked; nullptr (and a
        // JS error) for an unknown layer or origin.
        QObject* create_sprite(const QString& path, const QString& layer, const QString& origin,
                double x, double y, const source_location& source);

        // nullopt (and a JS TypeError) when an option is wrong.
        std::optional<placement> read_placement(js_options& o);

        // sprite() and animation(): reads the sprite's own options from `o`.
        QObject* sprite_from(const QString& where, const QJSValue& path, js_options& o,
                const source_location& source);

        // text() and letters(): the text and its look; nullopt (and a JS
        // error) when something's wrong.
        std::optional<text_request> read_text(const QString& where, const QJSValue& text, js_options& o);
        // The family of `font`, a font file or an installed family, with its
        // identity for text_style_key(); nullopt (and a JS error) if there's no such font.
        std::optional<QPair<QString, QString>> find_font(const QString& where, const QString& font);
        // `block` (`text` in request's style) in the generated folder, unless
        // it's there already; its path for the sprite. Empty (and a JS
        // error) when it can't be made.
        QString text_image(const QString& where, const text_block& block, const QString& text,
                const text_request& request);
        // Warns about characters the font doesn't have.
        void check_font(const QString& where, const text_block& block, const text_request& request,
                const source_location& source);
        // A text sprite of `path` at x, y; nullptr (and a JS error) on failure.
        QObject* text_sprite(const QString& path, const QString& layer, const QString& origin,
                double x, double y, const QString& name, const source_location& source);

};
