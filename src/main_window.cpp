#include "main_window.h"
#include "audio/playback_controller.h"
#include "timeline_view.h"
#include "ui/preview_widget.h"
#include "scripting/script_host.h"
#include "menus.h"
#include "app_actions.h"
#include "project/osu_parser.h"
#include "project/project_file.h"
#include "project/project_creator.h"
#include "project/beatmap_updater.h"
#include "project/path_utils.h"
#include "project/asset_paths.h"
#include "project/storyboard_export.h"
#include "project/asset_check.h"
#include "project/text_files.h"
#include "core/osb_writer.h"
#include "core/scene_stats.h"
#include "ui/script_editor.h"
#include "ui/script_editor_factory.h"
#include "ui/script_title_bar.h"
#include "ui/dock_height_lock.h"
#include "ui/dock_title_bars.h"
#include "ui/dock_group.h"
#include "ui/script_tab_close.h"
#include "scripting/script_files.h"
#include "project/session.h"

#include <QAction>
#include <QKeySequence>
#include <QSignalBlocker>
#include <QAudio>
#include <QCloseEvent>
#include <QDockWidget>
#include <QToolBar>
#include <QComboBox>
#include <QSaveFile>
#include <QTimer>
#include <QMessageBox>
#include <QFile>
#include <QFileInfo>
#include <QTextStream>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFuture>
#include <QtConcurrent/QtConcurrentRun>
#include <QFileSystemWatcher>
#include <QLineEdit>
#include <QFileDialog>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QFontDatabase>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QSlider>
#include <QStyle>
#include <QToolButton>
#include <QWidgetAction>
#include <QGridLayout>

#include <algorithm>
#include <limits>

namespace {
    // Where an Output warning or error points to.
    constexpr int output_file_role = Qt::UserRole;
    constexpr int output_line_role = Qt::UserRole + 1;
    constexpr int output_column_role = Qt::UserRole + 2;

    // Settings for the script editor.
    const QString external_editor_key = QStringLiteral("script/external_editor");
    const QString run_on_save_key = QStringLiteral("script/run_on_save");

    QStringList find_osu_files(const QString& folder){
        QDir dir(folder);
        
        return dir.entryList(QStringList() << "*.osu", QDir::Files);
    }

    QString choose_osu_file(QWidget* parent, const QString& folder_path, const QStringList& osu_files){
        if(osu_files.isEmpty()){
            return {};
        }

        if(osu_files.size() == 1){
            return QDir(folder_path).filePath(osu_files.first());
        }

        bool ok = false;

        const QString choice = QInputDialog::getItem(
                parent,
                "Select Beatmap",
                "Choose Difficulty (.osu)",
                osu_files,
                0,
                false,
                &ok
                );

        if(!ok || choice.isEmpty()){
            return {};
        }

        return QDir(folder_path).filePath(choice);
    }

    // 180, or 123.45: as many decimals as the map has, up to 6 digits.
    QString bpm_text(double bpm){
        return QString::number(bpm, 'g', 6);
    }

    // "180", or "120–180" for a map that changes BPM.
    QString bpm_range_text(const beat_grid& grid){
        double low = std::numeric_limits<double>::infinity();
        double high = 0.0;

        for(const timing_section& section : grid.sections()){
            const double bpm = 60000.0 / section.beat_length;
            low = std::min(low, bpm);
            high = std::max(high, bpm);
        }

        const QString low_text = bpm_text(low);
        const QString high_text = bpm_text(high);

        return low_text == high_text ? low_text : low_text + QChar(0x2013) + high_text;
    }

    std::optional<BeatmapImportInfo> read_beatmap(const QString& beatmap_file_path, QString* error){
        const QFileInfo beatmap_file_info(beatmap_file_path);

        if(!beatmap_file_info.exists() ||
                !beatmap_file_info.isFile() ||
                !beatmap_file_info.isReadable()
                ){
            if(error){
                *error = QString("Beatmap file could not be opened: %1").arg(beatmap_file_path);
            }

            return std::nullopt;
        }

        const BeatmapImportInfo beatmap = parse_beatmap_metadata(beatmap_file_path);

        if(!beatmap.is_valid()){
            if(error){
                *error = "Beatmap metadata could not be parsed";
            }

            return std::nullopt;
        }

        return beatmap;
    }

    bool write_text_file(const QString& path, const QString& contents, QString* error){
        if(!QDir().mkpath(QFileInfo(path).absolutePath())){
            *error = QString("Could not create the folder for %1").arg(path);
            return false;
        }

        // QSaveFile writes to a temporary file and renames it over the
        // target, so a failed save never leaves a half-written script.
        QSaveFile file(path);

        if(!file.open(QIODevice::WriteOnly)){
            *error = QString("Could not open %1 for writing: %2").arg(path, file.errorString());
            return false;
        }

        const QByteArray data = contents.toUtf8();

        if(file.write(data) != data.size()){
            *error = QString("Could not write %1: %2").arg(path, file.errorString());
            file.cancelWriting();
            return false;
        }

        if(!file.commit()){
            *error = QString("Could not save %1: %2").arg(path, file.errorString());
            return false;
        }

        return true;
    }
}


static bool load_text_file(const QString& path, QString& contents, QString* error){
    if(error){
        error->clear();
    }

    QFile file(path);

    if(!file.open(QIODevice::ReadOnly | QIODevice::Text)){
        if(error){
            *error = QString("Could not open script file: %1").arg(file.errorString());
        }

        return false;
    }

    QTextStream stream(&file);
    contents = stream.readAll();

    return true;
}

MainWindow::MainWindow(QWidget* parent):
    QMainWindow(parent),
    m_timeline(new TimelineView(this)),
    m_preview(new PreviewWidget(this)),
    m_script(new script_host(this)),
    m_playback(new playback_controller(this))
{
    //center: preview
    setCentralWidget(m_preview);

    m_actions = new AppActions(this);

    //objectNames let saveState()/restoreState() remember the layout.
    //Without GroupedDragging a tab can't be dragged out of its group.
    setDockOptions(QMainWindow::AnimatedDocks | QMainWindow::AllowTabbedDocks);
    setTabPosition(Qt::AllDockWidgetAreas, QTabWidget::North);

    //bottom: timeline
    m_dock_timeline = new QDockWidget(tr("Timeline"), this);
    m_dock_timeline->setObjectName("dock_timeline");
    m_dock_timeline->setWidget(m_timeline);
    addDockWidget(Qt::BottomDockWidgetArea, m_dock_timeline);

    //bottom right: script output and errors
    create_output_dock();

    //the two stay where they are: compact, the panel changes height when
    //the tabs switch, and a tab moving under the cursor got dragged out
    pin_dock_group(this, {m_dock_timeline, m_dock_output}, Qt::BottomDockWidgetArea);

    //right: code editor (Monaco when available, plain text otherwise)
    m_dock_code = new QDockWidget(tr("Script (JS)"), this);
    m_dock_code->setObjectName("dock_script");
    addDockWidget(Qt::RightDockWidgetArea, m_dock_code);

    //the script files live in its title bar: tabs and the Files pop-up
    m_script_title = new ScriptTitleBar(m_dock_code);
    m_dock_code->setTitleBarWidget(m_script_title);

    QString editor_notice;
    attach_editor(create_script_editor(m_dock_code, &editor_notice));

    connect(m_script_title, &ScriptTitleBar::file_activated, this, [this](const QString& file){
        m_editor->show_file(file);
        m_editor->setFocus();
    });
    connect(m_script_title, &ScriptTitleBar::new_requested, this, &MainWindow::new_script_file);
    connect(m_script_title, &ScriptTitleBar::rename_requested, this, &MainWindow::rename_script_file);
    connect(m_script_title, &ScriptTitleBar::delete_requested, this, &MainWindow::delete_script_file);
    connect(m_script_title, &ScriptTitleBar::close_requested, this, &MainWindow::close_script_tabs_of);
    connect(m_script_title, &ScriptTitleBar::open_files_changed, this, &MainWindow::store_script_tabs);

    //tab keys, wherever the focus is in the Script panel (floating too)
    auto add_tab_key = [this](const QList<QKeySequence>& keys, auto handler){
        auto* action = new QAction(m_dock_code);
        action->setShortcuts(keys);
        action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
        m_dock_code->addAction(action);
        connect(action, &QAction::triggered, this, handler);
    };
    add_tab_key({QKeySequence(Qt::CTRL | Qt::Key_Tab)}, [this]{
        m_editor->show_file(m_script_title->neighbour(1));
    });
    add_tab_key({QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Tab), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_Backtab)}, [this]{
        m_editor->show_file(m_script_title->neighbour(-1));
    });
    add_tab_key({QKeySequence(Qt::CTRL | Qt::Key_W)}, [this]{
        close_script_tabs_of({m_editor->current_file()});
    });

    //once all docks exist: both watch every one of them
    m_dock_titles = new DockTitleBars(this, {m_dock_timeline, m_dock_output});
    m_timeline_lock = new DockHeightLock(this, m_dock_timeline);

    //files added, changed or deleted outside cosby; a burst of changes
    //(an editor saving through a temporary file) is one rescan
    m_script_watcher = new QFileSystemWatcher(this);
    m_rescan_timer = new QTimer(this);
    m_rescan_timer->setSingleShot(true);
    m_rescan_timer->setInterval(200);
    connect(m_script_watcher, &QFileSystemWatcher::directoryChanged, m_rescan_timer, qOverload<>(&QTimer::start));
    connect(m_script_watcher, &QFileSystemWatcher::fileChanged, m_rescan_timer, qOverload<>(&QTimer::start));
    connect(m_rescan_timer, &QTimer::timeout, this, &MainWindow::rescan_script_files);

    //click to focus, so Space (play/pause) works there
    m_preview->setFocusPolicy(Qt::ClickFocus);
    m_timeline->setFocusPolicy(Qt::ClickFocus);
    m_preview->addAction(m_actions->act_play_pause);
    m_timeline->addAction(m_actions->act_play_pause);

    create_toolbar();

    //playback drives the preview and the timeline's playhead
    connect(m_timeline, &TimelineView::requestSeek, m_playback, &playback_controller::seek);
    connect(m_timeline, &TimelineView::scrubStarted, m_playback, &playback_controller::begin_scrub);
    connect(m_timeline, &TimelineView::scrubFinished, m_playback, &playback_controller::end_scrub);
    connect(m_playback, &playback_controller::timeChanged, m_preview, &PreviewWidget::set_time_ms);
    connect(m_playback, &playback_controller::timeChanged, m_timeline, &TimelineView::setPlayheadMs);
    connect(m_playback, &playback_controller::timeChanged, this, &MainWindow::update_bpm_display);
    connect(m_playback, &playback_controller::playingChanged, this, &MainWindow::update_playback_action);
    connect(m_playback, &playback_controller::songProblem, this, [this](const QString& message){
        append_output(message, OutputKind::warning);
    });
    connect(m_playback, &playback_controller::sampleProblem, this, [this](const QString& path, const QString& reason){
        append_output(tr("%1: can't play this sound (%2)").arg(QDir::toNativeSeparators(path), reason),
                      OutputKind::warning);
    });

    //timeline -> code and preview
    connect(m_timeline, &TimelineView::sourceActivated, this, [this](const source_location& where){
        go_to_source(where.file, where.line);
    });
    connect(m_timeline, &TimelineView::layerVisibilityChanged, m_preview, &PreviewWidget::set_layer_visible);

    connect(m_script, &script_host::output, this, [this](const QString& text){
        append_output(text, OutputKind::print);
    });

    create_menus();
    m_actions->connect_slots(this);

    m_actions->menu_view->setToolTipsVisible(true);
    m_script_panel_action = add_panel_action(m_dock_code, tr("Show or hide the script editor (Alt+1)"),
                                             QKeySequence(Qt::ALT | Qt::Key_1));
    add_panel_action(m_dock_timeline, tr("Show or hide the timeline (Alt+2)"), QKeySequence(Qt::ALT | Qt::Key_2));
    add_panel_action(m_dock_output, tr("Show or hide the script output (Alt+3)"), QKeySequence(Qt::ALT | Qt::Key_3));
    m_actions->menu_view->addSeparator();
    m_actions->menu_view->addAction(m_timeline->compactAction());
    m_actions->menu_view->addAction(m_actions->act_external_editor);
    m_actions->menu_view->addSeparator();
    m_actions->menu_view->addAction(m_actions->act_preview_only);
    m_actions->menu_view->addAction(m_actions->act_reset_layout);
    rebuild_recent_menu();

    {
        // As they were left; no questions on the way in.
        QSettings settings;
        m_external_editor = settings.value(external_editor_key, false).toBool();
        m_run_on_save = settings.value(run_on_save_key, false).toBool();

        const QSignalBlocker block_external(m_actions->act_external_editor);
        const QSignalBlocker block_run(m_actions->act_run_on_save);
        m_actions->act_external_editor->setChecked(m_external_editor);
        m_actions->act_run_on_save->setChecked(m_run_on_save);
    }

    restore_window_layout();

    update_window_title();
    update_action_state();
    update_bpm_display();
    update_timeline_hint();

    if(!editor_notice.isEmpty()){
        show_info(editor_notice);
    }

    //once the window is up, so a failure's dialog shows on top of it
    QTimer::singleShot(0, this, &MainWindow::reopen_last_project);
}

MainWindow::~MainWindow() = default;

void MainWindow::create_toolbar(){
    auto* tb = addToolBar(tr("Main"));
    tb->setObjectName("toolbar_main");
    tb->setMovable(false);
    tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    tb->setIconSize(QSize(18, 18));

    tb->addAction(m_actions->act_open);
    tb->addAction(m_actions->act_save);
    tb->addSeparator();
    tb->addAction(m_actions->act_run);
    tb->addSeparator();
    tb->addAction(m_actions->act_play_pause);
    tb->addAction(m_actions->act_stop);
    create_audio_controls(tb);
    tb->addSeparator();

    //beatmap BPM (hidden until a project is open)
    m_bpm_label = new QLabel(tb);
    m_bpm_label->setObjectName("toolbar_bpm");
    m_bpm_action = tb->addWidget(m_bpm_label);

    //beat division selector
    auto* snap_label = new QLabel(tr("Snap "), tb);
    tb->addWidget(snap_label);

    auto* division_box = new QComboBox(tb);
    for(const int division : {1, 2, 3, 4, 6, 8, 12, 16, 32}){
        division_box->addItem(QString("1/%1").arg(division), division);
    }
    division_box->setCurrentIndex(division_box->findData(4));  // TimelineView's default
    division_box->setToolTip(tr("Beat snap divisor for the timeline"));
    division_box->setFocusPolicy(Qt::ClickFocus);

    connect(division_box, &QComboBox::currentIndexChanged, this, [this, division_box](int index){
        m_timeline->setSubdivision(division_box->itemData(index).toInt());
    });
    tb->addWidget(division_box);
}

void MainWindow::create_output_dock(){
    m_output = new QListWidget(this);
    m_output->setWordWrap(true);
    m_output->setUniformItemSizes(false);
    m_output->setSelectionMode(QAbstractItemView::SingleSelection);
    QFont output_font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    output_font.setPointSizeF(std::max(output_font.pointSizeF(), 11.0));
    m_output->setFont(output_font);
    m_output->setToolTip(tr("Script output. Double-click an error to jump to its line."));
    m_output->setMinimumSize(1, 1);     // no minimum: squeeze it as far as you like

    connect(m_output, &QListWidget::itemActivated, this, &MainWindow::on_output_activated);

    m_dock_output = new QDockWidget(tr("Output"), this);
    m_dock_output->setObjectName("dock_output");
    m_dock_output->setWidget(m_output);
    addDockWidget(Qt::BottomDockWidgetArea, m_dock_output);
    tabifyDockWidget(m_dock_timeline, m_dock_output);
}

void MainWindow::append_output(const QString& text, OutputKind kind){
    append_output(text, kind, source_location{});
}

void MainWindow::append_output(const QString& text, OutputKind kind, const source_location& where, int column){
    // Cap the panel so a print() in a big loop can't grow it forever.
    constexpr int max_items = 2000;

    while(m_output->count() >= max_items){
        delete m_output->takeItem(0);
    }

    auto* item = new QListWidgetItem(text, m_output);

    switch(kind){
        case OutputKind::info:
            item->setForeground(QColor(0x80, 0x80, 0x88));
            break;
        case OutputKind::print:
            break;
        case OutputKind::warning:
            item->setForeground(QColor(0xe5, 0xc0, 0x7b));
            item->setIcon(style()->standardIcon(QStyle::SP_MessageBoxWarning));
            break;
        case OutputKind::error:
            item->setForeground(QColor(0xf4, 0x87, 0x71));
            item->setIcon(style()->standardIcon(QStyle::SP_MessageBoxCritical));
            break;
    }

    if(where.known() && (kind == OutputKind::warning || kind == OutputKind::error)){
        item->setData(output_file_role, where.file);
        item->setData(output_line_role, where.line);
        item->setData(output_column_role, column);
    }

    m_output->scrollToItem(item);
}

void MainWindow::on_output_activated(QListWidgetItem* item){
    const int line = item ? item->data(output_line_role).toInt() : 0;

    if(line > 0){
        go_to_source(item->data(output_file_role).toString(), line,
                     std::max(1, item->data(output_column_role).toInt()));
    }
}

void MainWindow::go_to_source(const QString& file, int line, int column){
    if(line <= 0){
        return;
    }

    // The file is open in the other editor; the message says where.
    if(m_external_editor){
        return;
    }

    drop_preview_only();
    m_dock_code->show();
    m_dock_code->raise();

    if(file.isEmpty() || m_editor->has_file(file)){
        m_editor->go_to(file.isEmpty() ? m_editor->current_file() : file, line, column);
    }
}

void MainWindow::on_play(){
    m_playback->toggle_playback();
}

void MainWindow::on_stop(){
    m_playback->stop();
}

void MainWindow::update_playback_action(bool playing){
    QAction* action = m_actions->act_play_pause;

    action->setText(playing ? tr("&Pause") : tr("&Play"));
    action->setIcon(style()->standardIcon(playing ? QStyle::SP_MediaPause : QStyle::SP_MediaPlay));
}

void MainWindow::update_bpm_display(){
    const bool has_project = !m_project_file_path.isEmpty();
    const beat_grid& grid = m_timeline->beatGrid();

    // At the playhead: maps that change BPM show where they are.
    const QString text = has_project ? tr("%1 BPM ").arg(bpm_text(grid.bpm_at(double(m_playback->time())))) : QString();

    if(m_bpm_label->text() != text){
        m_bpm_label->setText(text);
    }

    const QString range = bpm_range_text(grid);
    const QString tip = range.contains(QChar(0x2013)) ? tr("Beatmap BPM at the playhead (%1 in this beatmap)").arg(range)
                                                      : tr("Beatmap BPM");

    if(m_bpm_label->toolTip() != tip){
        m_bpm_label->setToolTip(tip);
    }

    m_bpm_action->setVisible(has_project);
}


/**
 * fucntions for menu bar below
 */
//file
void MainWindow::create_menus(){
    Menus::build(menuBar(), m_actions);
}

void MainWindow::on_new_project_from_beatmap(){
    after_editor_sync([this]{
        if(maybe_save()){
            new_project_from_beatmap();
        }
    });
}

void MainWindow::new_project_from_beatmap(){
    const QString folder = QFileDialog::getExistingDirectory(
            this,
            "Select Beatmap Folder",
            QDir::homePath()
            );

    if(folder.isEmpty()){
        return;
    }

    const QStringList osu_files = find_osu_files(folder);
    if(osu_files.isEmpty()){
        report_error("Create Project Failed", QString("No .osu files found in:\n%1").arg(folder));
        return;
    }

    const QString osu_file_path = choose_osu_file(this, folder, osu_files);
    if(osu_file_path.isEmpty()){
        return;
    }

    const QString project_directory = QFileDialog::getExistingDirectory(
            this,
            "Select Empty Project Folder",
            QDir::homePath()
            );

    if(project_directory.isEmpty()){
        return;
    }

    QString error;

    const auto project_file_path = create_project_from_directory(
            folder,
            osu_file_path,
            project_directory,
            &error
            );

    if(!project_file_path.has_value()){
        report_error("Create Project Failed", error);
        return;
    }

    open_project_file(*project_file_path);
}

void MainWindow::on_update_beatmap(){
    if(m_project_file_path.isEmpty()){
        show_error("Open a project before updating its beatmap");
        return;
    }

    QString error;

    const auto project = load_project_file(m_project_file_path, &error);

    if(!project.has_value()){
        report_error("Update Beatmap Failed", error);
        return;
    }

    // The stored source is only a hint: lazer's external-edit mount is temporary.
    const QString start_directory = QFileInfo(project->source_directory).isDir()
        ? project->source_directory
        : QDir::homePath();

    const QString folder = QFileDialog::getExistingDirectory(
            this,
            "Select Updated Beatmap Folder",
            start_directory
            );

    if(folder.isEmpty()){
        return;
    }

    const QStringList osu_files = find_osu_files(folder);
    if(osu_files.isEmpty()){
        report_error("Update Beatmap Failed", QString("No .osu files found in:\n%1").arg(folder));
        return;
    }

    // Keep the current difficulty if it still exists, otherwise ask again
    // (renaming a difficulty in osu! renames its .osu file).
    const QString current_difficulty = QFileInfo(m_osu_file).fileName();

    const QString osu_file_path = osu_files.contains(current_difficulty)
        ? QDir(folder).filePath(current_difficulty)
        : choose_osu_file(this, folder, osu_files);

    if(osu_file_path.isEmpty()){
        return;
    }

    // Let go of the song file before its folder is replaced.
    m_playback->stop();
    const QString old_song = m_playback->song();
    m_playback->set_song({});

    const auto beatmap_file = update_beatmap_snapshot(
            m_project_file_path,
            folder,
            osu_file_path,
            &error
            );

    if(!beatmap_file.has_value()){
        m_playback->set_song(old_song);     // the old beatmap is still there
        report_error("Update Beatmap Failed", error);
        return;
    }

    const auto beatmap = read_beatmap(QDir(m_project_root).filePath(*beatmap_file), &error);

    if(!beatmap.has_value()){
        // The new copy is in place but unreadable: its song may still play.
        m_playback->set_song(old_song);
        report_error("Update Beatmap Failed", error);
        return;
    }

    // Only the beatmap is reloaded; the script editor (and unsaved edits) is untouched.
    apply_beatmap(*beatmap);

    show_info(tr("Beatmap updated: BPM %1").arg(bpm_range_text(m_timeline->beatGrid())));
}

void MainWindow::on_open_project(){
    after_editor_sync([this]{
        if(maybe_save()){
            open_project();
        }
    });
}

void MainWindow::open_project(){
    const QString project_file_path = QFileDialog::getOpenFileName(
            this,
            "Open Project",
            QDir::homePath(),
            "Cosby Projects (*.cosby)"
            );

    if(project_file_path.isEmpty()){
        return;
    }

    open_project_file(project_file_path);
}

void MainWindow::on_save_project(){
    if(m_project_root.isEmpty()){
        show_error("Open or create a project before saving");
        return;
    }

    after_editor_sync([this]{
        if(save_script_files({m_editor->current_file()})){
            run_after_save();
        }
    });
}

void MainWindow::on_save_all(){
    if(m_project_root.isEmpty()){
        show_error("Open or create a project before saving");
        return;
    }

    after_editor_sync([this]{
        if(save_script_files(m_editor->modified_files())){
            run_after_save();
        }
    });
}

bool MainWindow::save_script_files(const QStringList& files){
    if(m_project_root.isEmpty()){
        show_error("Open or create a project before saving");
        return false;
    }

    const QStringList changed = ScriptDiskSync::changed_on_disk(*m_editor, m_scripts_folder, files);

    if(!changed.isEmpty()){
        QMessageBox box(QMessageBox::Warning, tr("Changed Outside cosby"),
                changed.size() == 1 ? tr("%1 was changed by another program since cosby loaded it.").arg(changed.first())
                                    : tr("These files were changed by another program since cosby loaded them:\n\n%1").arg(changed.join('\n')),
                QMessageBox::Save | QMessageBox::Cancel, this);
        box.setInformativeText(tr("Saving writes over those changes with the text in cosby."));
        box.button(QMessageBox::Save)->setText(tr("Overwrite"));
        box.setDefaultButton(QMessageBox::Cancel);

        if(box.exec() != QMessageBox::Save){
            return false;
        }
    }

    for(const QString& file : files){
        const QString path = script_file_path(file);

        // Names come from the folder and the New/Rename checks, but never
        // write outside the scripts folder.
        if(path.isEmpty()){
            QMessageBox::critical(this, "Save Failed",
                    QString("%1 is outside the scripts folder:\n%2").arg(file, QDir::toNativeSeparators(m_scripts_folder)));
            return false;
        }

        const QString text = m_editor->text(file);
        QString error;

        if(!write_text_file(path, text, &error)){
            QMessageBox::critical(this, "Save Failed", error);
            return false;
        }

        m_editor->mark_saved(file, text);
        show_info(QString("Saved %1").arg(file));
    }

    return true;
}

bool MainWindow::maybe_save(){
    const QStringList modified = m_editor->modified_files();

    if(modified.isEmpty()){
        return true;
    }

    if(m_project_root.isEmpty()){
        const auto answer = QMessageBox::warning(this, "Unsaved Script",
                "This script is not part of a project and will be lost.\nDiscard it?",
                QMessageBox::Discard | QMessageBox::Cancel,
                QMessageBox::Cancel);

        return answer == QMessageBox::Discard;
    }

    QMessageBox box(QMessageBox::Warning, tr("Unsaved Changes"),
            modified.size() == 1 ? tr("Save changes to %1?").arg(modified.first())
                                 : tr("Save changes to these files?\n\n%1").arg(modified.join('\n')),
            QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
    box.setDefaultButton(QMessageBox::Save);

    if(modified.size() > 1){
        box.button(QMessageBox::Save)->setText(tr("Save All"));
    }

    const int answer = box.exec();

    if(answer == QMessageBox::Save){
        return save_script_files(modified);
    }

    return answer == QMessageBox::Discard;
}

void MainWindow::closeEvent(QCloseEvent* event){
    if(m_close_confirmed){
        event->accept();
        return;
    }

    // The editor may still have to deliver its last keystroke; ask after that.
    event->ignore();

    after_editor_sync([this]{
        if(!maybe_save()){
            return;
        }

        m_close_confirmed = true;
        save_window_layout();

        QSettings settings;
        remember_last_project(settings, m_project_file_path);

        // Not close() directly: this may still run inside closeEvent(),
        // where a nested close() is ignored by Qt.
        QTimer::singleShot(0, this, &QWidget::close);
    });
}

//project tab
void MainWindow::on_run_script(){
    after_editor_sync([this]{
        run_script();
    });
}

void MainWindow::on_run_on_save(bool on){
    m_run_on_save = on;
    QSettings().setValue(run_on_save_key, on);
}

void MainWindow::run_after_save(){
    if(m_run_on_save){
        run_script();
    }
}

bool MainWindow::run_script(){
    // Each run starts a fresh log; print() output arrives during evaluate().
    m_output->clear();

    // What the editor shows runs, saved or not; files it doesn't have come
    // from the scripts folder.
    script_sources sources;
    sources.folder = m_scripts_folder;
    sources.start_file = m_start_file;
    sources.beatmap = m_beatmap;

    // Without a project, text sprites get no images, like every other sprite.
    if(!m_project_root.isEmpty()){
        sources.generated_folder = QDir(m_project_root).filePath(generated_folder_name);
        sources.asset_folders = asset_folders(m_project_root, m_asset_root);
    }

    // An external editor's files are on disk; without a project there's
    // only the editor's text.
    if(!m_external_editor || m_scripts_folder.isEmpty()){
        for(const QString& file : m_editor->files()){
            sources.texts.insert(file, m_editor->text(file));
        }
    }

    QElapsedTimer run_timer;
    run_timer.start();
    const auto error = m_script->evaluate(sources);
    const qint64 run_ms = run_timer.elapsed();

    if(error.has_value()){
        QList<ScriptError> errors;
        const bool in_script = !error->in_preload && error->where.known();

        if(in_script){
            errors.append(ScriptError{error->where.line, 0, error->message, false, error->where.file});
        }

        m_editor->show_errors(errors);

        // One multi-arg call: chained .arg() would substitute into a message containing "%2".
        QString message = QString("%1: %2").arg(
                    error->in_preload ? QStringLiteral("Preload error") : QStringLiteral("Error"),
                    error->message);

        if(error->where.known()){
            message += QString(" (%1)").arg(error->where.text());
        }

        append_output(message, OutputKind::error, in_script ? error->where : source_location{},
                      std::max(1, error->column));
        show_output();

        m_last_run = ScriptRun::failed;
        update_timeline_hint();
        return false;
    }

    m_last_run = ScriptRun::succeeded;
    update_timeline_hint();

    m_preview->set_scene(&m_script->current_scene());
    m_timeline->setScene(&m_script->current_scene());

    const scene& sc = m_script->current_scene();

    // Text images this run didn't use; a failed run keeps them, as the
    // Preview and the Timeline still show the scene before it.
    remove_unused_text_images(sources.generated_folder, sc);

    // A failed run never gets here, so the footer keeps describing the
    // scene the Timeline still shows.
    measure_run(sc, run_ms);

    // Without a project there's nowhere to find sound files.
    m_playback->set_samples(sc.samples, m_project_root.isEmpty()
            ? QStringList() : asset_folders(m_project_root, m_asset_root));
    const QString result = tr("Script ran successfully: %n sprite(s)", nullptr, int(sc.sprites.size()));

    show_info(result);

    // Every run, so a fixed file name or a newly added image shows up at once.
    // Missing files also get a yellow mark on the line that uses them.
    QList<ScriptError> warnings;

    if(m_project_root.isEmpty()){
        if(!sc.sprites.isEmpty() || !sc.samples.isEmpty()){
            append_output(tr("No project open: images can't be loaded, so the preview shows "
                             "magenta placeholders. Open or create a project to see them."),
                          OutputKind::warning);
        }
    }
    else{
        for(const asset_problem& problem : check_assets(sc, asset_folders(m_project_root, m_asset_root))){
            append_output(problem.message, OutputKind::warning, problem.source);

            if(problem.source.known()){
                warnings.append(ScriptError{problem.source.line, 0, problem.message, true, problem.source.file});
            }
        }
    }

    // Things the script did that work, but likely not as meant.
    for(const script_warning& warning : m_script->warnings()){
        append_output(warning.message, OutputKind::warning, warning.where);

        if(warning.where.known()){
            warnings.append(ScriptError{warning.where.line, 0, warning.message, true, warning.where.file});
        }
    }

    m_editor->show_errors(warnings);

    return true;
}

void MainWindow::on_export_osb(){
    if(m_project_root.isEmpty()){
        show_error("Open or create a project before exporting");
        return;
    }

    after_editor_sync([this]{
        export_storyboard();
    });
}

void MainWindow::export_storyboard(){
    // Export what the script makes now, not what it made at the last run.
    if(!run_script()){
        show_error("Nothing exported: fix the script error first");
        return;
    }

    const scene& sc = m_script->current_scene();

    QString error;
    const auto project = load_project_file(m_project_file_path, &error);

    if(!project.has_value()){
        report_error("Export Failed", error);
        return;
    }

    // The folder the beatmap came from is where osu! reads it. lazer's
    // external-edit folder is temporary, so it may be gone.
    QString target = project->source_directory;

    if(!QFileInfo(target).isDir()){
        target = QFileDialog::getExistingDirectory(
                this,
                "Choose the Beatmap Folder to Export To",
                QDir::homePath()
                );

        if(target.isEmpty()){
            return;
        }
    }

    const QString assets = QDir(m_project_root).filePath(assets_folder_name);

    const auto plan = plan_export(sc, target, osb_file_name(m_osu_file),
            m_project_root, assets, m_asset_root, &error);

    if(!plan.has_value()){
        report_error("Export Failed", error);
        return;
    }

    // Never overwrite silently.
    if(plan->replaces_files() || !plan->other_osb_files.isEmpty()){
        QStringList replaced;

        if(plan->osb_replaces){
            replaced << QFileInfo(plan->osb_path).fileName();
        }

        for(const asset_copy& copy : plan->copies){
            if(copy.replaces){
                replaced << copy.path;
            }
        }

        QString details;

        if(!replaced.isEmpty()){
            details += "This replaces:\n    " + replaced.join("\n    ");
        }

        if(!plan->other_osb_files.isEmpty()){
            if(!details.isEmpty()){
                details += "\n\n";
            }

            details += QString("Also in this folder: %1\nosu!lazer may load that instead of %2.")
                .arg(plan->other_osb_files.join(", "), QFileInfo(plan->osb_path).fileName());
        }

        QMessageBox box(QMessageBox::Question, "Export Storyboard",
                QString("Export the storyboard to\n%1?").arg(QDir::toNativeSeparators(plan->target_folder)),
                QMessageBox::Cancel, this);
        box.setInformativeText(details);
        QPushButton* export_button = box.addButton("Export", QMessageBox::AcceptRole);
        box.setDefaultButton(export_button);
        box.exec();

        if(box.clickedButton() != export_button){
            return;
        }
    }

    QList<osb_warning> warnings;
    const QString osb_text = write_osb(sc, &warnings);

    if(!apply_export(*plan, osb_text, &error)){
        report_error("Export Failed", error);
        return;
    }

    for(const QString& path : plan->missing){
        warnings.append({QString("%1: not found in assets/ or the beatmap folder; "
                                 "osu! will skip it").arg(path), source_location{}});
    }

    if(sc.sprites.isEmpty() && sc.samples.isEmpty()){
        warnings.append(osb_warning{"The storyboard is empty: the script made no sprites or samples", {}});
    }

    for(const osb_warning& warning : warnings){
        append_output(warning.message, OutputKind::warning, warning.source);
    }

    show_info(tr("Exported %n sprite(s) to %1", nullptr, int(sc.sprites.size()))
            .arg(QDir::toNativeSeparators(plan->osb_path)));

    if(!plan->copies.isEmpty()){
        show_info(tr("Copied %n file(s) into the beatmap folder", nullptr, int(plan->copies.size())));
    }

    if(!warnings.isEmpty()){
        show_output();
    }
}

//about tab
void MainWindow::on_about(){
    QMessageBox::about(this, "About cosby",
            QString("cosby storyboard editor\nWrite osu! storyboards in JavaScript, export them as .osb\n\nScript editor: %1")
                .arg(m_editor->backend_name()));
}

void MainWindow::show_info(const QString& message){
    append_output(message, OutputKind::info);
}

void MainWindow::show_output(){
    // Something to read there: out of Preview Only, and in front of the Timeline.
    drop_preview_only();
    m_dock_output->show();
    m_dock_output->raise();
}

void MainWindow::show_error(const QString& message){
    append_output(message, OutputKind::error);
    show_output();
}

void MainWindow::report_error(const QString& title, const QString& message){
    append_output(QString("%1: %2").arg(title, message), OutputKind::error);
    QMessageBox::critical(this, title, message);
}

/**
 * recent projects and window layout, stored with QSettings
 */
namespace {
    const char* const recent_key = "recentProjects";
    constexpr int max_recent = 8;

    QStringList load_recent(){
        return QSettings().value(recent_key).toStringList();
    }

    void store_recent(const QStringList& list){
        QSettings().setValue(recent_key, list);
    }
}

void MainWindow::add_recent_project(const QString& project_file_path){
    const QString path = QFileInfo(project_file_path).absoluteFilePath();

    QStringList list = load_recent();
    list.removeAll(path);
    list.prepend(path);

    while(list.size() > max_recent){
        list.removeLast();
    }

    store_recent(list);
    rebuild_recent_menu();
}

void MainWindow::rebuild_recent_menu(){
    QMenu* menu = m_actions->menu_recent;
    menu->clear();

    const QStringList list = load_recent();

    for(int i = 0; i < list.size(); ++i){
        const QString& path = list.at(i);
        const QFileInfo info(path);

        // "&1 name", with the folder in the tooltip.
        QString label = QString("%1 %2").arg(i + 1).arg(info.dir().dirName());
        if(i < 9){
            label.prepend('&');
        }

        QAction* action = menu->addAction(label);
        action->setToolTip(QDir::toNativeSeparators(path));

        connect(action, &QAction::triggered, this, [this, path]{
            open_recent_project(path);
        });
    }

    if(!list.isEmpty()){
        menu->addSeparator();
    }

    menu->addAction(m_actions->act_clear_recent);
    m_actions->act_clear_recent->setEnabled(!list.isEmpty());
    menu->setToolTipsVisible(true);
}

void MainWindow::open_recent_project(const QString& project_file_path){
    after_editor_sync([this, project_file_path]{
        if(!maybe_save() || forget_if_missing(project_file_path)){
            return;
        }

        open_project_file(project_file_path);
    });
}

bool MainWindow::forget_if_missing(const QString& project_file_path){
    if(QFileInfo::exists(project_file_path)){
        return false;
    }

    const auto answer = QMessageBox::warning(this, "Project Not Found",
            QString("%1\nno longer exists. Remove it from the recent list?")
                .arg(QDir::toNativeSeparators(project_file_path)),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);

    if(answer == QMessageBox::Yes){
        QStringList list = load_recent();
        list.removeAll(project_file_path);
        store_recent(list);
        rebuild_recent_menu();
    }

    return true;
}

void MainWindow::reopen_last_project(){
    // Taken, not read: one that fails isn't tried again next time. Opening
    // it remembers it again.
    QSettings settings;
    const QString path = take_last_project(settings);

    if(path.isEmpty() || !m_project_file_path.isEmpty() || forget_if_missing(path)){
        return;
    }

    open_project_file(path);    // a failure says why in a dialog
}

void MainWindow::store_script_tabs(){
    if(m_opening_project || m_project_file_path.isEmpty()){
        return;
    }

    QSettings settings;
    save_script_tabs(settings, m_project_file_path, {m_script_title->open_files(), m_script_title->current()},
                     load_recent());
}

void MainWindow::on_clear_recent_projects(){
    store_recent({});
    rebuild_recent_menu();
}

namespace {
    const QString timeline_compact_key = QStringLiteral("timeline/compact");
    // The panel's height outside compact mode, to go back to.
    const QString timeline_height_key = QStringLiteral("timeline/free_height");

    // Timeline's height in the default layout, tab bar included.
    constexpr int default_timeline_height = 260;

    // Bumped when the default arrangement changes, so old saved layouts are
    // dropped once. 1: Output became a tab next to Timeline.
    constexpr int layout_version = 1;
}

void MainWindow::restore_window_layout(){
    QSettings settings;

    if(!restoreGeometry(settings.value("window/geometry").toByteArray())){
        // First start: 1400x900, but never larger than the screen.
        QSize size(1400, 900);

        if(const QScreen* screen = this->screen()){
            size = size.boundedTo(screen->availableSize() * 0.9);
        }

        resize(size);
    }

    m_timeline_lock->set_free_height(settings.value(timeline_height_key, 0).toInt());
    m_timeline->setCompact(settings.value(timeline_compact_key, false).toBool());
    m_timeline_lock->set_height(m_timeline->isCompact() ? TimelineView::compactHeight() : 0);

    connect(m_timeline, &TimelineView::compactChanged, this, [this](bool compact){
        QSettings().setValue(timeline_compact_key, compact);
        m_timeline_lock->set_height(compact ? TimelineView::compactHeight() : 0);
    });

    if(!restoreState(settings.value("window/state").toByteArray(), layout_version)){
        apply_default_layout();
    }

    // A layout saved before they were pinned may have them floating or apart.
    pin_dock_group(this, {m_dock_timeline, m_dock_output}, Qt::BottomDockWidgetArea);
    apply_external_editor();
    update_dock_layout();
}

void MainWindow::update_dock_layout(){
    // restoreState() moves docks without telling them all.
    m_dock_titles->update();
    m_timeline_lock->update();
}

void MainWindow::save_window_layout(){
    // Its normal size is the one to come back to.
    m_script_title->leave_full_screen();

    QSettings settings;
    settings.setValue("window/geometry", saveGeometry());
    settings.setValue(timeline_height_key, m_timeline_lock->free_height());

    // Closed in Preview Only: keep the panels for next time.
    settings.setValue("window/state", m_layout_before_preview_only.isEmpty()
            ? saveState(layout_version) : m_layout_before_preview_only);
}

void MainWindow::apply_default_layout(){
    // Adding a dock again moves it.
    for(QDockWidget* dock : {m_dock_code, m_dock_timeline, m_dock_output}){
        dock->setFloating(false);
    }

    addDockWidget(Qt::RightDockWidgetArea, m_dock_code);
    addDockWidget(Qt::BottomDockWidgetArea, m_dock_timeline);
    tabifyDockWidget(m_dock_timeline, m_dock_output);

    for(QDockWidget* dock : {m_dock_code, m_dock_timeline, m_dock_output}){
        dock->show();
    }
    m_dock_timeline->raise();

    // Give the script editor a useful share of the width.
    resizeDocks({m_dock_code}, {width() * 2 / 5}, Qt::Horizontal);
    resizeDocks({m_dock_timeline}, {default_timeline_height}, Qt::Vertical);

    // Compact, the lock keeps it small; this is the height to go back to.
    m_timeline_lock->set_free_height(default_timeline_height);
    apply_external_editor();
    update_dock_layout();
}

QAction* MainWindow::add_panel_action(QDockWidget* dock, const QString& tip, const QKeySequence& key){
    // Our own action instead of the dock's toggleViewAction(), which would
    // close a panel that's only behind another tab.
    auto* action = new QAction(dock->windowTitle(), this);
    action->setCheckable(true);
    action->setChecked(dock->toggleViewAction()->isChecked());
    action->setShortcut(key);
    action->setShortcutContext(Qt::ApplicationShortcut);    // floating panels too
    action->setToolTip(tip);
    addAction(action);
    m_actions->menu_view->addAction(action);

    connect(action, &QAction::triggered, this, [this, dock, action]{
        toggle_panel(dock);
        // It toggled itself on the click; the dock decides.
        action->setChecked(dock->toggleViewAction()->isChecked());
    });
    // Closed with its own button, shown by Reset Layout, ...
    connect(dock->toggleViewAction(), &QAction::toggled, action, &QAction::setChecked);

    // Whether the panel is in front: Qt reports tab switches here too.
    connect(dock, &QDockWidget::visibilityChanged, dock, [dock](bool visible){
        dock->setProperty("cosby_in_front", visible);
    });

    return action;
}

void MainWindow::toggle_panel(QDockWidget* dock){
    const bool open = dock->toggleViewAction()->isChecked();

    if(!open){
        // Showing a panel ends Preview Only, but only this one comes back.
        drop_preview_only();
        dock->show();
        dock->raise();
    }
    else if(!dock->property("cosby_in_front").toBool()){
        dock->raise();
    }
    else{
        dock->hide();
    }
}

void MainWindow::on_preview_only(bool on){
    if(on){
        m_script_title->leave_full_screen();
        m_layout_before_preview_only = saveState(layout_version);

        for(QDockWidget* dock : {m_dock_code, m_dock_timeline, m_dock_output}){
            dock->hide();
        }

        m_preview->show_note(tr("Preview only: Ctrl+Shift+F to show the panels"));
        return;
    }

    if(m_layout_before_preview_only.isEmpty()){
        return;     // already dropped
    }

    restoreState(m_layout_before_preview_only, layout_version);
    m_layout_before_preview_only.clear();
    apply_external_editor();
    update_dock_layout();
    m_preview->show_note({});
}

void MainWindow::drop_preview_only(){
    if(m_layout_before_preview_only.isEmpty()){
        return;
    }

    m_layout_before_preview_only.clear();
    m_preview->show_note({});

    const QSignalBlocker block(m_actions->act_preview_only);
    m_actions->act_preview_only->setChecked(false);
}

void MainWindow::on_external_editor(bool on){
    if(on == m_external_editor){
        return;
    }

    auto apply = [this, on]{
        m_external_editor = on;
        QSettings().setValue(external_editor_key, on);
        apply_external_editor();
        update_action_state();

        if(on){
            show_info(tr("Using an external editor: Run Script (F5) reads the script files from disk"));
            return;
        }

        // Up to date with what the other editor did.
        rescan_script_files();
        drop_preview_only();
        m_dock_code->show();
        m_dock_code->raise();
    };

    if(!on){
        apply();
        return;
    }

    // What the hidden editor has unsaved would never run; settle it first.
    after_editor_sync([this, apply]{
        if(!maybe_save()){
            const QSignalBlocker block(m_actions->act_external_editor);
            m_actions->act_external_editor->setChecked(false);
            return;
        }

        // Still unsaved: those were discarded.
        discard_script_changes(*m_editor, *m_script_title, m_editor->modified_files(),
                               [this](const QString& file){ return script_disk_text(file); });
        apply();
    });
}

void MainWindow::apply_external_editor(){
    m_script_panel_action->setEnabled(!m_external_editor);
    m_script_panel_action->setToolTip(m_external_editor
            ? tr("Turned off while View > Use External Editor is on")
            : tr("Show or hide the script editor (Alt+1)"));

    if(m_external_editor){
        m_script_title->leave_full_screen();
        m_dock_code->hide();
    }
}

void MainWindow::on_reset_layout(){
    drop_preview_only();
    apply_default_layout();
}

bool MainWindow::open_project_file(const QString& project_file_path){
    QString error;

    // Read before anything of the new project can overwrite them.
    const script_tabs tabs = load_script_tabs(QSettings(), project_file_path);

    const auto project = load_project_file(project_file_path, &error);

    if(!project.has_value()){
        report_error("Open Project Failed", error);

        return false;
    }

    const QString project_root = QFileInfo(project_file_path).absolutePath();

    QString beatmap_file_path = project->beatmap_file;

    if(QDir::isRelativePath(beatmap_file_path)){
        beatmap_file_path = QDir(project_root).filePath(beatmap_file_path);
    }

    const auto beatmap = read_beatmap(beatmap_file_path, &error);

    if(!beatmap.has_value()){
        report_error("Open Project Failed", error);

        return false;
    }

    // The start file's folder is the scripts folder. cosby writes, renames
    // and deletes files there, so it must be inside the project.
    const QString root = QDir::cleanPath(QFileInfo(project_root).absoluteFilePath());
    const QString start_path = QDir::cleanPath(QDir(root).absoluteFilePath(project->script_file));

    if(start_path == root || !same_or_child_path(root, start_path)){
        report_error("Open Project Failed", QString("The project's script file is outside the project folder:\n%1")
                .arg(QDir::toNativeSeparators(start_path)));
        return false;
    }

    const QString scripts_folder = QFileInfo(start_path).absolutePath();
    const QString start_file = QFileInfo(start_path).fileName();

    QMap<QString, QString> scripts;
    QString start_text;

    if(!load_text_file(start_path, start_text, &error)){
        report_error("Open Project Failed", error);
        return false;
    }

    scripts.insert(start_file, start_text);

    // The others are only imported; one that can't be read is left out
    // (and fails the run where it's imported).
    QStringList unreadable;

    for(const QString& file : list_script_files(scripts_folder)){
        QString text;

        if(file == start_file){
            continue;
        }

        if(load_text_file(QDir(scripts_folder).filePath(file), text, nullptr)){
            scripts.insert(file, text);
        }
        else{
            unreadable.append(file);
        }
    }

    //Only replace the current project after everything loads successfully
    m_project_file_path = project_file_path;
    m_project_root = project_root;

    // Projects from before assets/ existed get one, so there's an obvious
    // place for storyboard images (failing is harmless: nothing is in it).
    QDir(project_root).mkpath(assets_folder_name);
    m_scripts_folder = scripts_folder;
    m_start_file = start_file;

    // Drop everything that belonged to the previous project.
    m_playback->stop();
    m_playback->set_samples({}, {});
    m_preview->set_scene(nullptr);
    m_timeline->setScene(nullptr);
    clear_run_status();
    m_timeline->showAllLayers();
    m_output->clear();
    m_last_run = ScriptRun::none;

    apply_beatmap(*beatmap);

    // The tabs it had last time, the start file's without any.
    m_opening_project = true;
    m_editor->set_files(scripts, start_file);
    update_file_list();
    m_script_title->set_open_files(tabs.files);
    m_editor->show_file(tabs.current);
    m_opening_project = false;
    store_script_tabs();

    m_disk_sync.clear();
    watch_script_folders();

    add_recent_project(project_file_path);

    QSettings settings;
    remember_last_project(settings, project_file_path);

    update_window_title();
    update_action_state();
    update_bpm_display();
    update_timeline_hint();

    show_info(tr("Opened %1").arg(QDir::toNativeSeparators(project_file_path)));

    for(const QString& file : unreadable){
        append_output(tr("%1: can't read this script file, so it isn't in the editor").arg(file),
                      OutputKind::warning);
    }

    return true;
}

void MainWindow::apply_beatmap(const BeatmapImportInfo& beatmap){
    m_asset_root = beatmap.beatmap_folder;
    m_osu_file = beatmap.osu_file_path;
    m_audio_file = beatmap.audio_file;
    m_background_file = beatmap.background_file;
    m_beatmap = beatmap.beatmap;

    m_timeline->setBeatGrid(m_beatmap.grid());
    m_preview->set_asset_folders(asset_folders(m_project_root, m_asset_root));
    m_playback->set_song(beatmap_file_path(m_audio_file));
    m_preview->set_placeholder_background(beatmap_file_path(m_background_file));

    // The difficulty (in the title) and BPM can change on a beatmap update.
    update_window_title();
    update_bpm_display();
}

QString MainWindow::beatmap_file_path(const QString& name) const{
    if(name.isEmpty() || m_asset_root.isEmpty()){
        return {};
    }

    // Not find_asset(): a missing song still gets a path, so the warning
    // can name it.
    const QString file = normalize_asset_path(name);

    return is_safe_asset_path(file) ? QDir(m_asset_root).filePath(file) : QString();
}

void MainWindow::measure_run(const scene& sc, qint64 run_ms){
    const int generation = ++m_run_generation;
    m_run_stats = measure_scene(sc);
    m_run_ms = run_ms;
    show_run_status();

    if(m_run_stats.is_empty()){
        return;
    }

    // A copy (cheap: shared until changed), as the next run replaces the
    // script's scene. Dropped if the window goes first.
    QtConcurrent::run(osb_size, sc).then(this, [this, generation](qint64 bytes){
        if(generation == m_run_generation){
            m_run_stats.osb_bytes = bytes;
            show_run_status();
        }
    });
}

void MainWindow::show_run_status(){
    m_timeline->setStatus(scene_stats_texts(m_run_stats), scene_stats_details(m_run_stats, m_run_ms),
            m_run_stats.osb_bytes >= large_osb_bytes);
}

void MainWindow::clear_run_status(){
    ++m_run_generation;
    m_run_stats = {};
    m_timeline->setStatus({});
}

void MainWindow::update_timeline_hint(){
    QString hint;

    switch(m_last_run){
        case ScriptRun::failed:
            hint = tr("Script error: see Output");
            break;
        case ScriptRun::succeeded:
            hint = tr("The script made no sprites yet");
            break;
        case ScriptRun::none:
            hint = m_project_file_path.isEmpty()
                ? tr("Open or create a project to start")
                : tr("Press F5 (or Run) to run the script");
            break;
    }

    m_timeline->setEmptyHint(hint);
}

namespace {
    // Slider positions (0-100) are loudness as heard; the outputs want gain.
    float slider_gain(int position){
        return float(QAudio::convertVolume(position / 100.0, QAudio::LogarithmicVolumeScale,
                                           QAudio::LinearVolumeScale));
    }

    constexpr const char* music_volume_key = "audio/music_volume";
    constexpr const char* sample_volume_key = "audio/sample_volume";
    constexpr const char* muted_key = "audio/muted";
}

void MainWindow::create_audio_controls(QToolBar* tb){
    QSettings settings;

    //volume: click mutes, the arrow opens the sliders
    m_mute_button = new QToolButton(tb);
    m_mute_button->setObjectName("toolbar_mute");
    m_mute_button->setCheckable(true);
    m_mute_button->setPopupMode(QToolButton::MenuButtonPopup);
    m_mute_button->setFocusPolicy(Qt::NoFocus);

    auto* menu = new QMenu(m_mute_button);
    auto* panel = new QWidget(menu);
    auto* grid = new QGridLayout(panel);
    grid->setContentsMargins(10, 8, 10, 8);

    auto add_slider = [&](int row, const QString& label, const char* key, auto apply){
        auto* slider = new QSlider(Qt::Horizontal, panel);
        slider->setRange(0, 100);
        slider->setMinimumWidth(160);
        slider->setValue(std::clamp(settings.value(key, 100).toInt(), 0, 100));

        auto* value = new QLabel(panel);
        value->setMinimumWidth(36);
        value->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

        auto update = [this, slider, value, key, apply](int position){
            value->setText(tr("%1%").arg(position));
            (m_playback->*apply)(slider_gain(position));
            QSettings().setValue(key, position);
        };

        connect(slider, &QSlider::valueChanged, this, update);
        update(slider->value());

        grid->addWidget(new QLabel(label, panel), row, 0);
        grid->addWidget(slider, row, 1);
        grid->addWidget(value, row, 2);
    };

    add_slider(0, tr("Music"), music_volume_key, &playback_controller::set_music_volume);
    add_slider(1, tr("Samples"), sample_volume_key, &playback_controller::set_sample_volume);

    auto* panel_action = new QWidgetAction(menu);
    panel_action->setDefaultWidget(panel);
    menu->addAction(panel_action);
    m_mute_button->setMenu(menu);

    m_mute_button->setChecked(settings.value(muted_key, false).toBool());
    m_playback->set_muted(m_mute_button->isChecked());
    connect(m_mute_button, &QToolButton::toggled, this, [this](bool muted){
        m_playback->set_muted(muted);
        QSettings().setValue(muted_key, muted);
        update_mute_button();
    });
    update_mute_button();
    tb->addWidget(m_mute_button);

    //speed, for checking timing; not saved, so every session starts at 1x
    auto* speed_box = new QComboBox(tb);
    speed_box->setObjectName("toolbar_speed");
    speed_box->setToolTip(tr("Playback speed (the song keeps its pitch)"));
    speed_box->setFocusPolicy(Qt::ClickFocus);

    for(const double rate : {1.0, 0.75, 0.5, 0.25}){
        speed_box->addItem(QString::fromUtf8("%1\u00d7").arg(rate), rate);
    }

    connect(speed_box, &QComboBox::currentIndexChanged, this, [this, speed_box](int index){
        m_playback->set_rate(speed_box->itemData(index).toDouble());
    });
    tb->addWidget(speed_box);
}

void MainWindow::update_mute_button(){
    const bool muted = m_mute_button->isChecked();

    m_mute_button->setIcon(style()->standardIcon(muted ? QStyle::SP_MediaVolumeMuted : QStyle::SP_MediaVolume));
    m_mute_button->setToolTip(muted ? tr("Sound off: click to turn it on, or use the arrow for volume")
                                    : tr("Sound on: click to mute, or use the arrow for volume"));
}

void MainWindow::attach_editor(ScriptEditor* editor){
    m_editor = editor;
    editor->setMinimumSize(1, 1);       // no minimum width

    // A fallback editor takes the failed one's place.
    m_dock_code->setWidget(editor);

    connect(editor, &ScriptEditor::modified_changed, this, &MainWindow::update_modified_state);
    connect(editor, &ScriptEditor::files_changed, this, &MainWindow::update_file_list);
    connect(editor, &ScriptEditor::current_file_changed, m_script_title, &ScriptTitleBar::set_current);
    connect(editor, &ScriptEditor::save_requested, this, &MainWindow::on_save_project);
    connect(editor, &ScriptEditor::run_requested, this, &MainWindow::on_run_script);
    connect(editor, &ScriptEditor::failed, this, &MainWindow::on_editor_failed);

    update_file_list();
}

void MainWindow::on_editor_failed(const QString& reason){
    ScriptEditor* failed_editor = m_editor;

    if(qobject_cast<ScriptEditor*>(sender()) != failed_editor){
        return;
    }

    // Keep the text and the saved/unsaved state; only the widget changes.
    ScriptEditor* fallback = create_plain_script_editor(m_dock_code);
    fallback->restore_state(*failed_editor);

    failed_editor->disconnect(this);
    attach_editor(fallback);

    // Deferred: this slot runs inside a signal of the failed editor.
    failed_editor->hide();
    failed_editor->deleteLater();

    show_error(QString("%1. Switched to the plain text editor.").arg(reason));
}

void MainWindow::after_editor_sync(std::function<void()> action){
    m_editor->sync(std::move(action));
}

void MainWindow::update_window_title(){
    QString title = "cosby";

    if(!m_project_file_path.isEmpty()){
        title += " - " + QFileInfo(m_project_file_path).completeBaseName();

        // .osu files are named "Artist - Title (Creator) [Difficulty].osu"
        const QString osu_name = QFileInfo(m_osu_file).completeBaseName();
        const qsizetype open = osu_name.lastIndexOf('[');
        const qsizetype close = osu_name.lastIndexOf(']');

        if(open >= 0 && close > open){
            title += " " + osu_name.mid(open, close - open + 1);
        }
    }

    // [*] is where Qt shows the unsaved-changes marker.
    setWindowTitle(title + "[*]");
    setWindowModified(m_editor && m_editor->is_modified());
}

void MainWindow::update_action_state(){
    const bool has_project = !m_project_file_path.isEmpty();

    m_actions->act_new_script->setEnabled(has_project);
    // An external editor saves its own files.
    m_actions->act_save->setEnabled(has_project && !m_external_editor);
    m_actions->act_save_all->setEnabled(has_project && !m_external_editor && !m_editor->modified_files().isEmpty());
    m_script_title->set_editable(has_project);
    m_actions->act_update_beatmap->setEnabled(has_project);
    m_actions->act_export->setEnabled(has_project);
}

void MainWindow::update_modified_state(){
    update_window_title();
    m_script_title->set_modified(m_editor->modified_files());
    update_action_state();
}

void MainWindow::update_file_list(){
    QStringList files = m_editor->files();
    sort_script_files(files);

    m_script_title->set_files(files, m_start_file);
    m_script_title->set_current(m_editor->current_file());
    update_modified_state();
}

/**
 * script files: new, rename, delete, and changes on disk
 */
namespace {
    bool is_reserved_word(const QString& word){
        static const QStringList words{
            "await", "break", "case", "catch", "class", "const", "continue", "debugger", "default",
            "delete", "do", "else", "enum", "export", "extends", "false", "finally", "for", "function",
            "if", "implements", "import", "in", "instanceof", "interface", "let", "new", "null",
            "package", "private", "protected", "public", "return", "static", "super", "switch",
            "this", "throw", "true", "try", "typeof", "var", "void", "while", "with", "yield",
            "arguments", "eval"};

        return words.contains(word);
    }

    // "fx/big-stars.js" -> "export function big_stars(){\n}\n"
    QString starter_text(const QString& file){
        QString name = QFileInfo(file).completeBaseName();

        for(QChar& c : name){
            if(!(c.isLetterOrNumber() || c == '_' || c == '$') || c.unicode() > 127){
                c = '_';
            }
        }

        if(name.isEmpty() || name.front().isDigit() || is_reserved_word(name)){
            name.prepend('_');
        }

        return QString("export function %1(){\n}\n").arg(name);
    }

    // Asks for a script file name until it's a usable one; empty on Cancel.
    QString ask_script_file_name(QWidget* parent, const QString& title, const QString& prompt,
                                 const QString& start, const QStringList& existing){
        QString input = start;
        QString error;

        for(;;){
            bool ok = false;
            const QString label = error.isEmpty() ? prompt : QString("%1.\n\n%2").arg(error, prompt);

            input = QInputDialog::getText(parent, title, label, QLineEdit::Normal, input, &ok);

            if(!ok){
                return {};
            }

            const QString file = script_file_name(input, existing, &error);

            if(!file.isEmpty()){
                return file;
            }
        }
    }
}

std::optional<QString> MainWindow::script_disk_text(const QString& file) const{
    const QString path = script_file_path(file);

    if(path.isEmpty() || !QFileInfo(path).isFile()){
        return std::nullopt;
    }

    return read_script_text(path);
}

QString MainWindow::script_file_path(const QString& file) const{
    if(m_scripts_folder.isEmpty() || file.isEmpty()){
        return {};
    }

    const QString path = QDir::cleanPath(QDir(m_scripts_folder).absoluteFilePath(file));

    return path != m_scripts_folder && same_or_child_path(m_scripts_folder, path) ? path : QString();
}

QStringList MainWindow::existing_script_files() const{
    QStringList files = m_editor->files();

    for(const QString& file : list_script_files(m_scripts_folder)){
        if(!files.contains(file)){
            files.append(file);
        }
    }

    return files;
}

void MainWindow::on_new_script_file(){
    new_script_file(QString());
}

void MainWindow::new_script_file(const QString& folder){
    if(m_project_root.isEmpty()){
        show_error("Open or create a project before adding script files");
        return;
    }

    const QString file = ask_script_file_name(this, tr("New Script File"),
            tr("File name in the scripts folder, e.g. \"stars.js\" or \"fx/stars.js\":"),
            folder.isEmpty() ? QString() : folder + '/', existing_script_files());

    if(file.isEmpty()){
        return;
    }

    const QString path = script_file_path(file);

    // Not a script file (so not in the list), but the name is taken.
    if(QFileInfo::exists(path)){
        QMessageBox::critical(this, tr("New Script File"), tr("%1 already exists").arg(file));
        return;
    }

    const QString text = starter_text(file);
    QString error;

    if(path.isEmpty() || !write_text_file(path, text, &error)){
        QMessageBox::critical(this, tr("New Script File"), path.isEmpty() ? tr("%1 is outside the scripts folder").arg(file) : error);
        return;
    }

    m_editor->add_file(file, text);
    go_to_source(file, 1);
    show_info(tr("Created %1").arg(file));
}

void MainWindow::rename_script_file(const QString& file){
    if(m_project_root.isEmpty() || file == m_start_file || !m_editor->has_file(file)){
        return;
    }

    QStringList others = existing_script_files();
    others.removeAll(file);

    const QString renamed = ask_script_file_name(this, tr("Rename Script File"),
            tr("New name for %1 in the scripts folder.\n"
               "Imports of it in other files keep the old name: change them yourself.").arg(file),
            file, others);

    if(renamed.isEmpty() || renamed == file){
        return;
    }

    const QString from = script_file_path(file);
    const QString to = script_file_path(renamed);

    if(from.isEmpty() || to.isEmpty()){
        QMessageBox::critical(this, tr("Rename Failed"), tr("%1 is outside the scripts folder").arg(renamed));
        return;
    }

    // Only a change of case may land on the file itself.
    if(QFileInfo::exists(to) && renamed.compare(file, Qt::CaseInsensitive) != 0){
        QMessageBox::critical(this, tr("Rename Failed"), tr("%1 already exists").arg(renamed));
        return;
    }

    // A file that was deleted outside cosby but still has unsaved text only
    // lives in the editor.
    if(QFileInfo::exists(from)){
        if(!QDir().mkpath(QFileInfo(to).absolutePath()) || !QFile::rename(from, to)){
            QMessageBox::critical(this, tr("Rename Failed"), tr("Could not rename %1 to %2").arg(file, renamed));
            return;
        }
    }

    m_script_title->rename_tab(file, renamed);   // keeps its place
    m_editor->rename_file(file, renamed);
    show_info(tr("Renamed %1 to %2").arg(file, renamed));
}

void MainWindow::delete_script_file(const QString& file){
    if(m_project_root.isEmpty() || file == m_start_file || !m_editor->has_file(file)){
        return;
    }

    const QString question = m_editor->is_modified(file)
            ? tr("Delete %1 and its unsaved changes?\nThis can't be undone.").arg(file)
            : tr("Delete %1?\nThis can't be undone.").arg(file);

    if(QMessageBox::question(this, tr("Delete Script File"), question,
                             QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes){
        return;
    }

    const QString path = script_file_path(file);

    if(path.isEmpty() || (QFileInfo::exists(path) && !QFile::remove(path))){
        QMessageBox::critical(this, tr("Delete Failed"), tr("Could not delete %1").arg(file));
        return;
    }

    // The next tab, not whichever file the editor would pick.
    if(file == m_editor->current_file()){
        m_editor->show_file(m_script_title->tab_after_closing({file}));
    }

    m_editor->remove_file(file);
    show_info(tr("Deleted %1").arg(file));
}

void MainWindow::close_script_tabs_of(const QStringList& files){
    after_editor_sync([this, files]{
        script_tab_close_hooks hooks;

        hooks.ask = [this](const QStringList& modified){
            QMessageBox box(QMessageBox::Warning, tr("Unsaved Changes"),
                    modified.size() == 1 ? tr("Save changes to %1 before closing it?").arg(modified.first())
                                         : tr("Save changes to these files before closing them?\n\n%1").arg(modified.join('\n')),
                    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
            box.setInformativeText(tr("Discard puts them back as they are on disk."));
            box.setDefaultButton(QMessageBox::Save);

            if(modified.size() > 1){
                box.button(QMessageBox::Save)->setText(tr("Save All"));
            }

            return QMessageBox::StandardButton(box.exec());
        };
        hooks.save = [this](const QStringList& modified){
            return save_script_files(modified);
        };
        hooks.disk_text = [this](const QString& file){
            return script_disk_text(file);
        };

        close_script_tabs(*m_editor, *m_script_title, files, hooks);
    });
}

void MainWindow::watch_script_folders(){
    const QStringList watched = m_script_watcher->directories() + m_script_watcher->files();

    if(!watched.isEmpty()){
        m_script_watcher->removePaths(watched);
    }

    if(m_scripts_folder.isEmpty()){
        return;
    }

    // Like list_script_files(): hidden folders don't count.
    QStringList folders{m_scripts_folder};
    QDirIterator it(m_scripts_folder, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);

    while(it.hasNext()){
        folders.append(it.next());
    }

    // The files too, for changes to their text. Editors that save through
    // a temporary file replace the file, which drops it from the watcher:
    // each rescan adds them again.
    QStringList paths = folders;

    for(const QString& file : list_script_files(m_scripts_folder)){
        paths.append(QDir(m_scripts_folder).filePath(file));
    }

    m_script_watcher->addPaths(paths);
}

void MainWindow::rescan_script_files(){
    if(m_scripts_folder.isEmpty()){
        return;
    }

    // New subfolders and replaced files need watching again.
    watch_script_folders();

    // Whether a file has unsaved changes is only known once the editor
    // delivered its last keystroke.
    after_editor_sync([this]{
        const ScriptDiskSync::changes changes = m_disk_sync.update(*m_editor, *m_script_title, m_scripts_folder, m_start_file);

        // A run starts a fresh log: the notes go after it.
        if(changes.any()){
            run_after_save();
        }

        for(const QString& file : changes.reloaded){
            show_info(tr("Reloaded %1: it was changed outside cosby").arg(file));
        }

        for(const QString& file : changes.conflicts){
            append_output(tr("%1 was changed outside cosby. Your unsaved changes here are kept; "
                             "saving asks before writing over the other version.").arg(file),
                          OutputKind::warning);
        }
    });
}
