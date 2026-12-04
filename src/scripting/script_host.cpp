#include "scripting/script_host.h"

#include "core/name_hint.h"
#include "scripting/js_beatmap.h"
#include "scripting/js_bridge.h"
#include "scripting/script_files.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJSEngine>
#include <QJSValue>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QUrl>

script_host::script_host(QObject* parent) : QObject(parent){
    reset_engine();
}

script_host::~script_host() = default;

void script_host::reset_engine(){
    // The old engine takes the bridge, the console and every sprite handle
    // of the last run with it.
    eng_ = std::make_unique<QJSEngine>();
    bridge_ = new js_bridge(eng_.get(), &sc_, eng_.get());

    // The native bridge stays hidden; scripts use the SceneApi wrapper below,
    // which tells the bridge which script file and line created each sprite.
    eng_->globalObject().setProperty("__cosby_scene", eng_->newQObject(bridge_));

    //simple print() ???????
    //
    //not very simple now lmaooo
    auto* native = new NativeConsole(eng_.get());
    connect(native, &NativeConsole::printed, this, &script_host::output);

    eng_->globalObject().setProperty("__native", eng_->newQObject(native));

    eng_->evaluate(
            QStringLiteral(R"JS(
            function print(){
             var out = "";
             for(var i = 0; i < arguments.length; ++i){
               if(i){
                   out += " ";
                }
                out += String(arguments[i]);
             }
             __native.print(out);
            }

            //console.* aliases:
            var console = { log: print, warn: print, error: print };

            //SceneApi: same API as the native bridge, plus where it was called.
            //Stack frames look like "name@file:///.../fx/stars.js#module:12";
            //the first module frame is the script line that called sprite().
            //This bootstrap and preload code aren't modules, so they're skipped.
            //
            //Modules are strict, and in strict code `return f(x)` is a tail
            //call: V4 drops the caller's frame, so a helper that ends in
            //`return SceneApi.sprite(...)` would vanish from the stack. Bound
            //functions are never tail-called, hence the bind().
            var SceneApi = (function(native){
                var module_frame = /@(.*#module):(\d+)\s*$/;

                function caller(){
                    var frames = String(new Error().stack || "").split("\n");

                    for(var i = 0; i < frames.length; ++i){
                        var match = module_frame.exec(frames[i]);
                        if(match){
                            return { url: match[1], line: Number(match[2]) };
                        }
                    }

                    return { url: "", line: 0 };
                }

                return Object.freeze({
                    sprite: function(path, options){
                        var at = caller();
                        return native.sprite(path, options === undefined ? {} : options, at.url, at.line);
                    }.bind(null),
                    add_sprite: function(path, layer, origin, x, y){
                        var at = caller();
                        return native.add_sprite(path, layer, origin, x, y, at.url, at.line);
                    }.bind(null),
                    animation: function(path, options){
                        var at = caller();
                        return native.animation(path, options === undefined ? {} : options, at.url, at.line);
                    }.bind(null),
                    text: function(text, options){
                        var at = caller();
                        return native.text(text, options === undefined ? {} : options, at.url, at.line);
                    }.bind(null),
                    letters: function(text, options){
                        var at = caller();
                        return native.letters(text, options === undefined ? {} : options, at.url, at.line);
                    }.bind(null),
                    sample: function(time, path, options){
                        var at = caller();
                        native.sample(time, path, options === undefined ? {} : options, at.url, at.line);
                    }.bind(null)
                });
            })(__cosby_scene);
            )JS"),
            QStringLiteral("<bootstrap>")   //filename for error stacks
            );
}

void script_host::install_beatmap(const beatmap_data& data){
    auto* beatmap = new js_beatmap(eng_.get(), data, eng_.get());

    // Bound for the same reason as SceneApi's functions: an error in a
    // helper points at the script line that called it. Optional divisors
    // default here, so the native side always gets one to check.
    const QJSValue make = eng_->evaluate(
            QStringLiteral(R"JS(
            (function(data, native){
                function freeze(value){
                    if(value !== null && typeof value === "object" && !Object.isFrozen(value)){
                        Object.freeze(value);
                        for(var key in value){
                            freeze(value[key]);
                        }
                    }
                    return value;
                }

                data.bpmAt = function(time){
                    return native.bpmAt(time);
                }.bind(null);
                data.beatLengthAt = function(time){
                    return native.beatLengthAt(time);
                }.bind(null);
                data.snap = function(time, divisor){
                    return native.snap(time, divisor === undefined ? 1 : divisor);
                }.bind(null);
                data.beats = function(startTime, endTime, divisor){
                    return native.beats(startTime, endTime, divisor === undefined ? 1 : divisor);
                }.bind(null);

                return freeze(data);
            })
            )JS"),
            QStringLiteral("<bootstrap>")
            );

    eng_->globalObject().setProperty("Beatmap", make.call({beatmap->data(), eng_->newQObject(beatmap)}));
}

namespace {
    /**
     * The line of a preload error. Errors thrown by the SceneApi wrapper or
     * the native bridge (a bad option, say) point into <bootstrap>; the first
     * <preload> frame of the stack is the line that made the call.
     */
    int preload_error_line(const QJSValue& error){
        const QString file = QStringLiteral("<preload>");
        const QString encoded = QStringLiteral("%3Cpreload%3E");
        const QString error_file = error.property("fileName").toString();

        if(error_file.endsWith(file) || error_file.endsWith(encoded)){
            return error.property("lineNumber").toInt();
        }

        // Frames look like "name@file:%3Cpreload%3E:12".
        static const QRegularExpression frame(QStringLiteral("(?:<preload>|%3Cpreload%3E):(\\d+)\\s*$"));

        for(const QString& line : error.property("stack").toString().split('\n')){
            const auto match = frame.match(line);

            if(match.hasMatch()){
                return match.captured(1).toInt();
            }
        }

        return error.property("lineNumber").toInt();
    }

    // A path that stays inside the folder it's relative to.
    bool is_inside(const QString& relative){
        const QString clean = QDir::cleanPath(relative);

        return !clean.isEmpty() && !QDir::isAbsolutePath(clean)
            && clean != QStringLiteral("..") && !clean.startsWith(QStringLiteral("../"));
    }

    bool write_text(const QString& path, const QString& text){
        QDir().mkpath(QFileInfo(path).absolutePath());

        QFile file(path);
        const QByteArray data = text.toUtf8();

        return file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(data) == data.size();
    }

    // The script files of `sources` in `folder`, unsaved texts over the files on disk.
    std::optional<QString> copy_sources(const script_sources& sources, const QString& folder){
        const QDir from(sources.folder);
        const QDir to(folder);

        for(const QString& file : list_script_files(sources.folder)){
            const QString target = to.filePath(file);

            if(sources.texts.contains(file)){
                continue;
            }

            to.mkpath(QFileInfo(target).absolutePath());

            if(!QFile::copy(from.filePath(file), target)){
                return QStringLiteral("Couldn't read %1").arg(file);
            }
        }

        for(auto it = sources.texts.cbegin(); it != sources.texts.cend(); ++it){
            if(!is_inside(it.key())){
                return QStringLiteral("%1 isn't inside the scripts folder").arg(it.key());
            }

            if(!write_text(to.filePath(it.key()), it.value())){
                return QStringLiteral("Couldn't prepare %1 to run").arg(it.key());
            }
        }

        return std::nullopt;
    }

    // Line `line` (1-based) of a file, or empty.
    QString line_of(const QString& path, int line){
        QFile file(path);

        if(line <= 0 || !file.open(QIODevice::ReadOnly)){
            return {};
        }

        const QStringList lines = QString::fromUtf8(file.readAll()).split('\n');

        return line <= lines.size() ? lines.at(line - 1) : QString();
    }

    // The line of `importer` that imports `file` (by its name in quotes), or 0.
    int import_line(const QString& importer_path, const QString& file){
        QFile importer(importer_path);

        if(!importer.open(QIODevice::ReadOnly)){
            return 0;
        }

        const QString name = QFileInfo(file).fileName();
        const QStringList lines = QString::fromUtf8(importer.readAll()).split('\n');

        for(int i = 0; i < lines.size(); ++i){
            const QString& text = lines.at(i);
            const bool names_file = text.contains(name + '\'') || text.contains(name + '"') || text.contains(name + '`');

            if(names_file && (text.contains(QStringLiteral("import")) || text.contains(QStringLiteral("from")))){
                return i + 1;
            }
        }

        return 0;
    }

    /**
     * Modules run in strict mode, where assigning to a name that was never
     * declared (`total = 10`, `for (i = 0; ...)`) is an error instead of
     * quietly making a global. Says so when that's what happened on the line.
     */
    void add_strict_mode_hint(script_error& error, const QString& folder){
        static const QRegularExpression not_defined(QStringLiteral("^ReferenceError: ([\\w$]+) is not defined$"));
        const auto match = not_defined.match(error.message);

        if(!match.hasMatch() || !error.where.known()){
            return;
        }

        // `name =`, `name += `, `name++`, `++name`, `for (name of/in ...)`.
        const QString name = QRegularExpression::escape(match.captured(1));
        const QRegularExpression assigned(QStringLiteral(
                "(?<![\\w$.])%1\\s*(?:[-+*/%&|^]?=(?!=)|\\+\\+|--)"
                "|(?:\\+\\+|--)\\s*%1(?![\\w$])"
                "|(?<![\\w$.])%1\\s+(?:of|in)\\b").arg(name));

        if(assigned.match(line_of(QDir(folder).filePath(error.where.file), error.where.line)).hasMatch()){
            error.message += QStringLiteral(". Scripts run in strict mode: declare it first with let, const or var");
        }
    }
}

std::optional<script_error> script_host::evaluate(const script_sources& sources, const QString& preload_source){
    reset_engine();
    install_beatmap(sources.beatmap);

    // The copy is what runs: the engine reads the files itself, and the
    // unsaved editor text has to be among them.
    QTemporaryDir copy;

    if(!copy.isValid()){
        bridge_->begin_run();
        return script_error{QStringLiteral("Couldn't make a folder to run the scripts in: %1").arg(copy.errorString())};
    }

    const QString folder = copy.path();
    bridge_->begin_run(folder, sources.generated_folder, sources.asset_folders);   //fresh scene

    if(const auto problem = copy_sources(sources, folder)){
        return script_error{*problem};
    }

    if(!preload_source.isEmpty()){
        const QJSValue pre = eng_->evaluate(preload_source, "<preload>");

        if(pre.isError()){
            return script_error{pre.toString(), source_location{QString(), preload_error_line(pre)}, 0, true};
        }
    }

    const QString start = QDir(folder).filePath(sources.start_file);

    if(!is_inside(sources.start_file) || !QFileInfo(start).isFile()){
        return script_error{QStringLiteral("The start file %1 doesn't exist").arg(sources.start_file)};
    }

    const QJSValue result = eng_->importModule(start);

    // A run that worked gives the start file's module namespace. Anything
    // else is what was thrown: an Error, or any value (`throw "stop"`),
    // which comes back as itself without an error flag.
    const QJSValue tag = eng_->evaluate(QStringLiteral("(function(v){ return Object.prototype.toString.call(v); })"))
            .call({result});

    if(tag.toString() != QStringLiteral("[object Module]")){
        return module_error(result, folder);
    }

    return std::nullopt;
}

const QList<script_warning>& script_host::warnings() const{
    return bridge_->warnings();
}

std::optional<script_error> script_host::evaluate(const QString& source, const QString& preload_source){
    script_sources sources;
    sources.texts.insert(sources.start_file, source);

    return evaluate(sources, preload_source);
}

script_error script_host::module_error(const QJSValue& error, const QString& module_folder) const{
    const QString message = error.toString();

    /**
     * A file that can't load (a syntax error, or an import of a file that
     * doesn't exist) arrives as one message, the failing file on the last
     * line:
     *
     *   SyntaxError: Importing module failed:
     *       file:///.../main.js#module: Script file:///.../fx/bad.js#module unavailable
     *       file:///.../fx/bad.js#module:3:5: Expected token `identifier'
     */
    if(message.contains(QStringLiteral("Importing module failed:"))){
        static const QRegularExpression failed(QStringLiteral("^\\s*(.+?#module)(?::(\\d+):(\\d+))?: (.*)$"));
        static const QRegularExpression unavailable(QStringLiteral("^\\s*(.+?#module): Script (.+?#module) unavailable$"));

        const QStringList lines = message.split('\n');
        const auto last = failed.match(lines.constLast());

        if(last.hasMatch()){
            const QString url = last.captured(1);
            const QString file = bridge_->source_file(url);

            const bool missing = !QFileInfo::exists(QUrl(url).toLocalFile());

            if(!missing){
                script_error e{QStringLiteral("SyntaxError: %1").arg(last.captured(4))};

                if(!file.isEmpty()){
                    e.where = source_location{file, last.captured(2).toInt()};
                    e.column = last.captured(3).toInt();
                }

                return e;
            }

            // The line before names the file with the import.
            const auto importer = lines.size() >= 2 ? unavailable.match(lines.at(lines.size() - 2))
                                                    : QRegularExpressionMatch();
            script_error e;

            if(file.isEmpty()){
                const QString outside = QDir(module_folder).relativeFilePath(QUrl(url).toLocalFile());

                e.message = QStringLiteral("Can't import \"%1\": imports must stay inside the scripts folder").arg(outside);
            }
            else{
                e.message = QStringLiteral("Can't import \"%1\": there's no such file in the scripts folder.%2").arg(
                        file, did_you_mean(file, list_script_files(module_folder))).trimmed();
            }

            if(importer.hasMatch()){
                const QString importer_file = bridge_->source_file(importer.captured(1));

                if(!importer_file.isEmpty()){
                    e.where = source_location{importer_file,
                            import_line(QDir(module_folder).filePath(importer_file), QUrl(url).toLocalFile())};
                }
            }

            return e;
        }

        return script_error{message};
    }

    script_error e{message};

    QString file = bridge_->source_file(error.property("fileName").toString());
    int line = error.property("lineNumber").toInt();

    // Thrown by the SceneApi wrapper or the native bridge (a bad option,
    // say): the first module frame of the stack is the line that made the call.
    if(file.isEmpty()){
        static const QRegularExpression frame(QStringLiteral("@(.*#module):(\\d+)\\s*$"));

        for(const QString& text : error.property("stack").toString().split('\n')){
            const auto match = frame.match(text);

            if(match.hasMatch()){
                file = bridge_->source_file(match.captured(1));
                line = match.captured(2).toInt();
                break;
            }
        }
    }

    if(!file.isEmpty() && line > 0){
        e.where = source_location{file, line};
    }

    add_strict_mode_hint(e, module_folder);
    return e;
}
