#pragma once
#include <QMainWindow>

#include "core/scene_stats.h"
#include "project/beatmap_data.h"
#include "ui/script_disk_sync.h"

#include <functional>
#include <optional>

class QAction;
class QCloseEvent;
class QKeySequence;
class QDockWidget;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QFileSystemWatcher;
class QTimer;
class QToolBar;
class QToolButton;
class TimelineView;
class PreviewWidget;
class ScriptEditor;
class ScriptTitleBar;
class DockHeightLock;
class DockTitleBars;
struct source_location;
class script_host;
class AppActions;
class playback_controller;
struct BeatmapImportInfo;

class MainWindow : public QMainWindow {
    Q_OBJECT

    public:
        explicit MainWindow(QWidget* parent = nullptr);
        ~MainWindow() override;

    public slots:
        //playback
        void on_play();     // toggles play/pause
        void on_stop();

        //file tab
        void on_new_project_from_beatmap();
        void on_run_script();
        void on_run_on_save(bool on);
        void on_open_project();
        void on_new_script_file();
        void on_save_project();     // the file being edited
        void on_save_all();
        void on_clear_recent_projects();

        //project tab
        void on_update_beatmap();
        void on_export_osb();

        //view tab
        void on_preview_only(bool on);
        // Scripts edited in another program: no Script panel, runs read the disk.
        void on_external_editor(bool on);
        void on_reset_layout();

        //about tab
        void on_about();

    protected:
        void closeEvent(QCloseEvent* event) override;

    private:
        void create_menus();
        void create_toolbar();
        // Volume popup and speed box; settings restored from QSettings.
        void create_audio_controls(QToolBar* tb);
        void update_mute_button();
        void create_output_dock();
        // Short notes go to the Output panel; errors also bring it forward.
        void show_info(const QString& message);
        void show_error(const QString& message);
        // Opens the Output panel and brings it in front of the Timeline.
        void show_output();

        // Failures the user has to notice (create/open/update): a dialog.
        void report_error(const QString& title, const QString& message);

        //output panel
        enum class OutputKind { info, print, warning, error };
        // Warnings and errors with a known `where` jump there on double-click.
        void append_output(const QString& text, OutputKind kind, const source_location& where, int column = 1);
        void append_output(const QString& text, OutputKind kind);
        void on_output_activated(QListWidgetItem* item);

        // Brings the Script panel forward and shows `file` (empty: the
        // current one) at the line.
        void go_to_source(const QString& file, int line, int column = 1);

        //recent projects + window layout (QSettings)
        void add_recent_project(const QString& project_file_path);
        void rebuild_recent_menu();
        void open_recent_project(const QString& project_file_path);
        // Asks whether to drop a project that's gone from the recent list;
        // false when it still exists.
        bool forget_if_missing(const QString& project_file_path);
        // On start: the project that was open when cosby was last closed.
        void reopen_last_project();
        void restore_window_layout();
        void save_window_layout();
        // Script on the right; Timeline and Output as tabs at the bottom,
        // Timeline in front. Shows every panel.
        void apply_default_layout();
        // Title bars and the compact timeline's height, after docks moved.
        void update_dock_layout();

        // View menu: a checkable panel toggle with a key. When the panel is
        // open but behind another tab, the key brings it to the front
        // instead of closing it.
        QAction* add_panel_action(QDockWidget* dock, const QString& tip, const QKeySequence& key);
        void toggle_panel(QDockWidget* dock);
        // Turns Preview Only off without bringing the other panels back.
        void drop_preview_only();
        // With an external editor the Script panel stays hidden, whatever
        // the layout says.
        void apply_external_editor();

        void update_bpm_display();
        void update_playback_action(bool playing);
      
        bool open_project_file(const QString& project_file_path);
        void apply_beatmap(const BeatmapImportInfo& beatmap);
        // A file of the beatmap copy, by the name the .osu gives it; empty
        // when there's no name or it points outside the folder. The file
        // may not exist.
        QString beatmap_file_path(const QString& name) const;

        // The timeline's hint while it has no rows, from the project and
        // the last script run.
        void update_timeline_hint();

        // The Timeline footer's status: what the last good run made. The
        // .osb size is worked out in the background and fills in after.
        void measure_run(const scene& sc, qint64 run_ms);
        void show_run_status();
        void clear_run_status();

        //script editor
        void attach_editor(ScriptEditor* editor);
        void on_editor_failed(const QString& reason);
        void after_editor_sync(std::function<void()> action);

        void new_project_from_beatmap();
        void open_project();
        // Runs the start file with the editor's texts (the files on disk with
        // an external editor); false (errors shown) when it fails.
        bool run_script();
        // After a save, with Run on Save on.
        void run_after_save();
        void export_storyboard();

        // Writes the editor texts of `files` to the scripts folder; stops
        // at the first failure (a dialog says why). Asks first when one was
        // changed by another program since it was loaded.
        bool save_script_files(const QStringList& files);

        // Asks what to do with unsaved script changes; false means cancel.
        bool maybe_save();

        //script files
        // A file's text in the scripts folder; nullopt when it isn't there.
        std::optional<QString> script_disk_text(const QString& file) const;
        // Where a file of the editor is on disk; empty without a project or
        // when it would be outside the scripts folder.
        QString script_file_path(const QString& file) const;
        // The editor's files and those on disk.
        QStringList existing_script_files() const;
        // `folder` starts the name, e.g. "fx"; empty for the top folder.
        void new_script_file(const QString& folder);
        void rename_script_file(const QString& file);
        void delete_script_file(const QString& file);
        // Closes their tabs, asking first about unsaved changes.
        void close_script_tabs_of(const QStringList& files);
        // The open tabs, saved for the project; next time it opens with them.
        void store_script_tabs();
        // Watches the scripts folder, its subfolders and script files (none
        // without a project).
        void watch_script_folders();
        // Brings in what other programs changed in the scripts folder (see
        // ScriptDiskSync); runs the script after, with Run on Save.
        void rescan_script_files();
        void update_file_list();
        // Unsaved-changes markers: window title, file picker, Save All.
        void update_modified_state();

        void update_window_title();
        void update_action_state();

    private:
        //timeline
        TimelineView* m_timeline = nullptr;
        QDockWidget* m_dock_timeline = nullptr;
        // Compact, it keeps the panel just tall enough while it's in front.
        DockHeightLock* m_timeline_lock = nullptr;

        //editor
        QDockWidget* m_dock_code = nullptr;
        ScriptTitleBar* m_script_title = nullptr;   // Files pop-up, tabs, new file
        // While a project opens its tabs aren't the ones to remember yet.
        bool m_opening_project = false;
        ScriptEditor* m_editor = nullptr;
        QFileSystemWatcher* m_script_watcher = nullptr;
        QTimer* m_rescan_timer = nullptr;
        ScriptDiskSync m_disk_sync;
        QAction* m_script_panel_action = nullptr;   // View > Script, Alt+1
        bool m_external_editor = false;
        bool m_run_on_save = false;
        script_host* m_script = nullptr;

        //output
        QDockWidget* m_dock_output = nullptr;
        QListWidget* m_output = nullptr;

        // Timeline and Output lose their title bar while tabbed.
        DockTitleBars* m_dock_titles = nullptr;

        // The layout to go back to when Preview Only is turned off; empty
        // while it's off.
        QByteArray m_layout_before_preview_only;

        //preview
        AppActions* m_actions = nullptr;
        PreviewWidget* m_preview = nullptr;

        //play/pause/seek, song and samples
        playback_controller* m_playback = nullptr;
        QToolButton* m_mute_button = nullptr;

        //toolbar BPM readout (no status bar: the timeline's clock is the
        //bottom-left corner of the window)
        QLabel* m_bpm_label = nullptr;
        QAction* m_bpm_action = nullptr;

        //project
        QString m_project_file_path;
        QString m_project_root;
        QString m_asset_root;
        // The start file's folder (absolute; empty without a project) and
        // the start file in it. Editor files are relative to the folder.
        QString m_scripts_folder;
        QString m_start_file = QStringLiteral("main.js");

        QString m_osu_file;
        QString m_audio_file;
        QString m_background_file;

        // What the scripts get as `Beatmap`; empty without a project.
        beatmap_data m_beatmap;

        // Set once the user agreed to close, so the re-sent close is accepted.
        bool m_close_confirmed = false;

        // The last script run since the project opened.
        enum class ScriptRun { none, succeeded, failed };
        ScriptRun m_last_run = ScriptRun::none;

        scene_stats m_run_stats;
        qint64 m_run_ms = 0;
        // Bumped by every measure and clear, so a late .osb size from an
        // older run is dropped.
        int m_run_generation = 0;
};
