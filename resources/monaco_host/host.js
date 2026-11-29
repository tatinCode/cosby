// Glue between Monaco and MonacoEditor (C++), see monaco_bridge.h.
(function () {
    'use strict';

    var MARKER_OWNER = 'cosby';

    var host = null;
    var editor = null;

    // One model per script file, by its path ("fx/stars.js"), at
    // file:///scripts/<path>, so the TypeScript worker can follow imports
    // between them for autocomplete.
    //
    // Models are never disposed: the worker caches files by name + version,
    // and a new model restarts at version 1, so a disposed and recreated
    // name would keep autocomplete on the old text. A removed file's model
    // is emptied and kept (dead) instead, ready to come back.
    var files = {};     // path -> { model, generation, live, view_state }
    var shown = null;   // path of the file on screen
    var placeholder = null;

    function file_entry(path) {
        var entry = files[path];

        if (!entry) {
            var model = monaco.editor.createModel('', 'javascript', monaco.Uri.file('/scripts/' + path));

            entry = { model: model, generation: 0, live: false, view_state: null };
            files[path] = entry;

            model.onDidChangeContent(function () {
                if (entry.live) {
                    host.notify_content_changed(path, model.getValue(), entry.generation);
                }
            });
        }

        return entry;
    }

    // For custom schemes URL.origin is "null", so Monaco would think its own
    // files are cross-origin and wrap workers in a blob: that cannot load
    // them. Point it at the (same-origin) worker script directly.
    window.MonacoEnvironment = {
        getWorkerUrl: function () {
            return new URL('vs/base/worker/workerMain.js', document.baseURI).href;
        }
    };

    function report_failure(message) {
        console.error('cosby: ' + message);

        if (host) {
            host.notify_failure(String(message));
        }
    }

    // Monaco rejects pending work with a "Canceled" error when a model is
    // replaced; that is expected, not a failure.
    window.addEventListener('unhandledrejection', function (event) {
        if (event.reason && event.reason.name === 'Canceled') {
            event.preventDefault();
        }
    });

    // Errors before the editor exists mean it will never start.
    window.addEventListener('error', function (event) {
        if (!editor) {
            report_failure(event.message || 'script error');
        }
    });

    // setValue() also clears the model's undo history. A reload keeps the
    // cursor and scroll position; restoring them clamps to the new text.
    function load_file(path, text, generation, keep_view) {
        var entry = file_entry(path);
        var view_state = null;

        if (keep_view) {
            view_state = path === shown ? editor.saveViewState() : entry.view_state;
        }

        entry.live = false;
        entry.model.setValue(text);
        entry.generation = generation;
        entry.view_state = path === shown ? null : view_state;
        entry.live = true;

        if (view_state && path === shown) {
            editor.restoreViewState(view_state);
        }
        monaco.editor.setModelMarkers(entry.model, MARKER_OWNER, []);
    }

    function show_file(path) {
        var entry = files[path];

        if (!entry || !entry.live) {
            return;
        }

        if (shown && files[shown] && shown !== path) {
            files[shown].view_state = editor.saveViewState();
        }

        shown = path;
        editor.setModel(entry.model);

        if (entry.view_state) {
            editor.restoreViewState(entry.view_state);
        }
    }

    function rename_file(from, to) {
        var old_entry = files[from];

        if (!old_entry || !old_entry.live) {
            return;
        }

        var entry = file_entry(to);
        var view_state = from === shown ? editor.saveViewState() : old_entry.view_state;

        entry.live = false;
        entry.model.setValue(old_entry.model.getValue());
        entry.generation = old_entry.generation;
        entry.view_state = view_state;
        entry.live = true;

        if (from === shown) {
            shown = to;
            editor.setModel(entry.model);

            if (view_state) {
                editor.restoreViewState(view_state);
            }
        }

        remove_file(from);
    }

    function remove_file(path) {
        var entry = files[path];

        if (!entry || path === shown) {
            return;
        }

        entry.live = false;
        entry.model.setValue('');
        entry.view_state = null;
        monaco.editor.setModelMarkers(entry.model, MARKER_OWNER, []);
    }

    function set_markers(errors) {
        var model = editor.getModel();

        if (!model) {
            return;
        }

        var markers = errors.map(function (error) {
            var line = Math.min(Math.max(1, error.line | 0), model.getLineCount());
            var start = error.column > 0
                ? error.column
                : Math.max(1, model.getLineFirstNonWhitespaceColumn(line));
            var end = Math.max(start + 1, model.getLineMaxColumn(line));

            return {
                severity: error.warning ? monaco.MarkerSeverity.Warning : monaco.MarkerSeverity.Error,
                message: String(error.message),
                startLineNumber: line,
                startColumn: start,
                endLineNumber: line,
                endColumn: end
            };
        });

        monaco.editor.setModelMarkers(model, MARKER_OWNER, markers);
    }

    function go_to(line, column) {
        var position = { lineNumber: Math.max(1, line), column: Math.max(1, column) };

        editor.setPosition(position);
        editor.revealPositionInCenter(position);
        editor.focus();
    }

    function start() {
        var ts = monaco.languages.typescript;

        // Scripts run in QJSEngine: plain ECMAScript, no DOM.
        ts.javascriptDefaults.setCompilerOptions({
            target: ts.ScriptTarget.ES2020,
            module: ts.ModuleKind.ESNext,
            moduleResolution: ts.ModuleResolutionKind.NodeJs,
            allowNonTsExtensions: true,
            allowJs: true,
            lib: ['es2020']
        });
        ts.javascriptDefaults.addExtraLib(host.type_definitions, 'file:///cosby.d.ts');

        // Shown until C++ hands over the files, then never again.
        placeholder = monaco.editor.createModel('', 'javascript', monaco.Uri.parse('inmemory://cosby/empty.js'));

        editor = monaco.editor.create(document.getElementById('editor'), {
            model: placeholder,
            theme: 'vs-dark',
            automaticLayout: true,
            fontSize: 15,
            lineHeight: 22,
            padding: { top: 8 },
            smoothScrolling: true,
            cursorBlinking: 'smooth',
            renderLineHighlight: 'all',
            bracketPairColorization: { enabled: true },
            tabSize: 4,
            insertSpaces: true,
            minimap: { enabled: false },
            // A narrow gutter: no icon column (errors are squiggles), room
            // for 3 digits (it widens past 999), folding arrows kept.
            glyphMargin: false,
            lineNumbersMinChars: 3,
            lineDecorationsWidth: 6,
            scrollBeyondLastLine: false,
            fixedOverflowWidgets: true
        });

        // Fallbacks in case a key reaches the page instead of the Qt shortcut.
        editor.addCommand(monaco.KeyMod.CtrlCmd | monaco.KeyCode.KeyS, function () {
            host.notify_save();
        });
        editor.addCommand(monaco.KeyCode.F5, function () {
            host.notify_run();
        });

        host.load_requested.connect(load_file);
        host.show_requested.connect(show_file);
        host.rename_requested.connect(rename_file);
        host.remove_requested.connect(remove_file);
        host.markers_requested.connect(set_markers);
        host.go_to_requested.connect(go_to);

        // Used by MonacoEditor::sync() through runJavaScript().
        window.cosbyGetText = function () {
            var entry = shown ? files[shown] : null;

            if (!entry || !entry.live) {
                return null;
            }

            return { file: shown, text: entry.model.getValue(), generation: entry.generation };
        };

        host.notify_ready();
    }

    if (typeof qt === 'undefined' || !qt.webChannelTransport) {
        console.error('cosby: no web channel transport');
        return;
    }

    new QWebChannel(qt.webChannelTransport, function (channel) {
        host = channel.objects.host;

        // Absolute, so workers resolve modules the same way as the page.
        require.config({ paths: { vs: new URL('vs', document.baseURI).href } });

        require(['vs/editor/editor.main'], function () {
            try {
                start();
            } catch (error) {
                report_failure((error && error.stack) || error);
            }
        }, function (error) {
            report_failure('could not load Monaco: ' + error);
        });
    });
})();
