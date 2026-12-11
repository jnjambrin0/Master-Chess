#include <eng/uci.hpp>

#include "main_window.hpp"

#include "app_icon.hpp"
#include "board_viewport.hpp"
#include "board_widget.hpp"
#include "engine_controller.hpp"
#include "evaluation_bar_widget.hpp"
#include "evaluation_display.hpp"
#include "game_sidebar.hpp"
#include "new_game_dialog.hpp"
#include "pgn.hpp"
#include "preferences_dialog.hpp"
#include "translation_manager.hpp"

#include <QAccessible>
#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QKeySequence>
#include <QLabel>
#include <QMessageBox>
#include <QPainter>
#include <QPixmap>
#include <QPushButton>
#include <QRandomGenerator>
#include <QResizeEvent>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStatusBar>
#include <QStringList>
#include <QStyle>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace {

constexpr int kWindowMinWidth = 640;
constexpr int kWindowMinHeight = 480;
constexpr int kWindowStartWidth = 1040;
constexpr int kWindowStartHeight = 720;
constexpr int kContentMargin = 10;
constexpr int kInspectorCollapseWidth = 820;
constexpr int kInspectorRestoreWidth = 900;
constexpr int kBundleBuildDirUpLevels = 4;
constexpr int kClockRefreshMs = 100;
constexpr int kStatusMessageMs = 2500;
constexpr qint64 kMillisecondsPerSecond = 1000;
constexpr qint64 kMillisecondsPerTenth = 100;
constexpr qint64 kSecondsPerMinute = 60;
constexpr qint64 kDetailedClockThresholdMs = 10000;
constexpr int kDecimalBase = 10;

[[nodiscard]] QString color_name(eng::Color color) {
    return color == eng::Color::Black ? MainWindow::tr("Black") : MainWindow::tr("White");
}

[[nodiscard]] QString promotion_name(eng::PieceType piece) {
    switch (piece) {
    case eng::PieceType::Queen:
        return MainWindow::tr("Queen");
    case eng::PieceType::Rook:
        return MainWindow::tr("Rook");
    case eng::PieceType::Bishop:
        return MainWindow::tr("Bishop");
    case eng::PieceType::Knight:
        return MainWindow::tr("Knight");
    default:
        return MainWindow::tr("Piece");
    }
}

// Only show the legally replayable prefix. Keep UCI input and the SAN conversion bounded.
[[nodiscard]] QStringList principal_variation(eng::Position position, const QStringList& pv) {
    constexpr qsizetype preview_moves = 16;
    QStringList line;
    for (const auto& token : pv) {
        if (line.size() == preview_moves) {
            line.append(QStringLiteral("…"));
            break;
        }
        if (token.size() > 5) {
            break;
        }
        const auto move = eng::move_from_uci(position, token.toStdString());
        if (!move) {
            break;
        }
        const auto san = gui::pgn::san_for_move(position, *move);
        eng::StateInfo state;
        if (!san || !position.make_move(*move, state)) {
            break;
        }
        line.append(QString::fromStdString(*san));
    }
    return line;
}

} // namespace

bool MainWindow::save_widget_snapshot(QWidget* widget, const QString& path) {
    if (widget == nullptr || path.isEmpty()) {
        return false;
    }
    if (!QDir{}.mkpath(QFileInfo{path}.absolutePath())) {
        return false;
    }
    // Qt's snapshot keeps logical geometry and device pixel ratio together.
    const auto pixels = widget->grab();
    QImage snapshot{pixels.size(), QImage::Format_RGB32};
    snapshot.setDevicePixelRatio(pixels.devicePixelRatio());
    snapshot.fill(widget->palette().window().color().rgb());
    QPainter painter{&snapshot};
    painter.drawPixmap(0, 0, pixels);
    painter.end();
    return snapshot.save(path, "PNG");
}

MainWindow::MainWindow(QWidget* parent)
    : MainWindow(GuiSettings::load(default_engine_path()), parent) {}

MainWindow::MainWindow(const GuiSettings& settings, QWidget* parent, NowProvider now_provider,
                       PgnPicker picker)
    : QMainWindow(parent), settings_{settings}, now_provider_{std::move(now_provider)},
      pgn_picker_{std::move(picker)}, inspector_user_visible_{settings.inspector_visible} {
    documents_.setMaxThreadCount(1);
    setWindowTitle(QStringLiteral("LocalChessEngine"));
    setWindowIcon(make_app_icon());
    setMinimumSize(kWindowMinWidth, kWindowMinHeight);
    setUnifiedTitleAndToolBarOnMac(true);
    (void)apply_application_language(settings_.ui_language);

    session_.start_new_game(NewGameConfig{.mode = GameMode::HumanVsHuman,
                                          .human_color = HumanColorChoice::White,
                                          .time_control = TimeControl{}});
    session_.begin_turn(now_provider_());

    // The session has just been reset, after construction of the member.
    // NOLINTNEXTLINE(cppcoreguidelines-prefer-member-initializer)
    board_bottom_color_ = session_.board_bottom_color();

    create_engine_controller();
    create_menus();
    create_toolbar();
    create_central_area();
    create_inspector();
    retranslate_ui();
    statusBar()->setSizeGripEnabled(false);
    info_timer_ = new QTimer(this); // NOLINT(cppcoreguidelines-owning-memory)
    info_timer_->setSingleShot(true);
    constexpr int kAnalysisRefreshMs = 80;
    info_timer_->setInterval(kAnalysisRefreshMs);
    connect(info_timer_, &QTimer::timeout, this, &MainWindow::flush_search_info);
    clock_timer_ = new QTimer(this); // NOLINT(cppcoreguidelines-owning-memory,
                                     // cppcoreguidelines-prefer-member-initializer)
    clock_timer_->setInterval(kClockRefreshMs);
    connect(clock_timer_, &QTimer::timeout, this, [this]() { refresh_clock(); });
    clock_timer_->setObjectName(QStringLiteral("gameClockTimer"));
    {
        // Saved dock visibility may reflect automatic compact collapse, not user intent.
        // Restoring it must not overwrite the separately persisted visibility preference.
        const QSignalBlocker visibility_blocker{inspector_dock_};
        if (!settings_.window_geometry.isEmpty()) {
            (void)restoreGeometry(settings_.window_geometry);
        } else {
            resize(kWindowStartWidth, kWindowStartHeight);
        }
        if (!settings_.window_state.isEmpty()) {
            (void)restoreState(settings_.window_state, GuiSettings::schema_version);
        }
        inspector_dock_->setVisible(inspector_user_visible_);
    }
    sync_board_from_game();
    QTimer::singleShot(0, this, [this]() { update_responsive_layout(); });
}

MainWindow::~MainWindow() {
    if (engine_controller_ == nullptr) {
        return;
    }
    QObject::disconnect(engine_controller_, nullptr, this, nullptr);
    if (engine_controller_->is_running()) {
        engine_controller_->quit_engine();
    }
}

bool MainWindow::save_board_snapshot(const QString& path) const {
    return save_widget_snapshot(board_widget_, path);
}

bool MainWindow::save_window_snapshot(const QString& path) {
    return save_widget_snapshot(this, path);
}

void MainWindow::create_engine_controller() {
    engine_controller_ = new EngineController(this); // NOLINT(cppcoreguidelines-owning-memory)
    apply_settings_to_engine();

    connect(engine_controller_, &EngineController::stateChanged, this,
            [this](EngineController::State) { handle_engine_state_changed(); });
    connect(engine_controller_, &EngineController::searchInfoReceived, this,
            [this](const EngineController::SearchInfo& info) { handle_engine_search_info(info); });
    connect(engine_controller_, &EngineController::bestMoveReceived, this,
            [this](const EngineController::BestMove& bestmove) {
                handle_engine_bestmove(bestmove.move);
            });
    connect(
        engine_controller_, &EngineController::errorOccurred, this, [this](const QString& message) {
            if (engine_to_move()) {
                session_.pause_clock(now_provider_());
            }

            session_.clear_queued_search(SearchPurpose::EngineMove);
            session_.clear_queued_search(SearchPurpose::Analysis);
            restart_engine_when_stopped_ = false;
            session_.set_analysis_paused(true);
            session_.cancel_search();
            engine_error_ = message;
            sync_board_from_game(MainWindow::tr("Engine error: %1").arg(message));
            QAccessibleAnnouncementEvent announcement{this, tr("Engine error: %1").arg(message)};
            QAccessible::updateAccessibility(&announcement);
        });
    connect(engine_controller_, &EngineController::engineEvent, this,
            [this](const QString& event_type, const QString& detail) {
                handle_engine_event(event_type, detail);
            });
}

void MainWindow::create_central_area() {
    auto* root = new QWidget(this); // NOLINT(cppcoreguidelines-owning-memory)
    root->setObjectName(QStringLiteral("mainContent"));
    root->setBackgroundRole(QPalette::Base);
    root->setForegroundRole(QPalette::Text);
    root->setAutoFillBackground(true);
    root->setAccessibleName(MainWindow::tr("Main content"));

    auto* layout = new QVBoxLayout(root); // NOLINT(cppcoreguidelines-owning-memory)
    layout->setContentsMargins(kContentMargin, kContentMargin, kContentMargin, kContentMargin);
    layout->setSpacing(0);

    board_area_ = new BoardViewport(root);
    board_area_->show_players();
    board_area_->setAccessibleName(tr("Board area"));
    evaluation_bar_ = board_area_->evaluation_bar();
    board_widget_ = board_area_->board();
    board_widget_->setObjectName(QStringLiteral("gameBoard"));
    board_widget_->set_motion_enabled(settings_.motion != GuiSettings::MotionPreference::Off);
    board_widget_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    connect(board_widget_, &BoardWidget::squareClicked, this,
            [this](int square_index) { handle_square_clicked(square_index); });
    connect(board_widget_, &BoardWidget::squareSelected, this, [this](int square_index) {
        const eng::Square square = eng::Square::from_index(square_index);
        if (human_can_move() && square.is_valid() && session_.game().select_square(square)) {
            sync_board_from_game();
        }
    });
    connect(board_widget_, &BoardWidget::moveGestureCompleted, this,
            [this](int from_square_index, int to_square_index) {
                handle_move_gesture(from_square_index, to_square_index);
            });
    connect(board_widget_, &BoardWidget::interactionCancelled, this, [this]() {
        session_.game().clear_selection();
        sync_board_from_game();
    });
    layout->addWidget(board_area_, 1);
    setCentralWidget(root);
}

void MainWindow::create_inspector() {
    // The window owns its dock through QObject parenting.
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    inspector_dock_ =
        new QDockWidget(tr("Inspector"), this); // NOLINT(cppcoreguidelines-owning-memory)
    inspector_dock_->setObjectName(QStringLiteral("inspectorDock"));
    inspector_dock_->setAllowedAreas(Qt::RightDockWidgetArea);
    inspector_dock_->setFeatures(QDockWidget::DockWidgetClosable);
    auto* no_title = new QWidget(inspector_dock_);
    no_title->setFixedHeight(0);
    inspector_dock_->setTitleBarWidget(no_title);

    game_sidebar_ = new GameSidebar(inspector_dock_); // NOLINT(cppcoreguidelines-owning-memory)
    game_sidebar_->set_navigation_actions(first_move_action_, previous_move_action_,
                                          next_move_action_, last_move_action_);
    connect(game_sidebar_, &GameSidebar::plyNavigationRequested, this,
            [this](qulonglong ply) { navigate_to_ply(static_cast<std::size_t>(ply)); });
    inspector_dock_->setWidget(game_sidebar_);
    game_sidebar_->set_analysis_action(analysis_toggle_action_);
    auto* dismiss = new QShortcut(QKeySequence{Qt::Key_Escape}, game_sidebar_);
    dismiss->setContext(Qt::WidgetWithChildrenShortcut);
    connect(dismiss, &QShortcut::activated, this, [this]() {
        if (compact_) {
            inspector_action_->setChecked(false);
        }
        board_widget_->setFocus(Qt::ShortcutFocusReason);
    });
    addDockWidget(Qt::RightDockWidgetArea, inspector_dock_);
    resizeDocks({inspector_dock_}, {settings_.inspector_width}, Qt::Horizontal);

    connect(inspector_dock_, &QDockWidget::visibilityChanged, this, [this](bool visible) {
        if (inspector_action_ != nullptr) {
            const QSignalBlocker blocker{inspector_action_};
            inspector_action_->setChecked(visible);
        }
    });
}

void MainWindow::toggle_inspector(bool visible) {
    if (!compact_) {
        inspector_user_visible_ = visible;
        inspector_auto_collapsed_ = false;
    }
    inspector_dock_->setVisible(visible);
    if (visible && compact_) {
        game_sidebar_->setFocus(Qt::ShortcutFocusReason);
    }
    if (!visible) {
        board_widget_->setFocus(Qt::ShortcutFocusReason);
    }
}

void MainWindow::show_analysis_tab() {
    inspector_action_->setChecked(true);
    game_sidebar_->show_analysis();
}

void MainWindow::update_responsive_layout() {
    if (inspector_dock_ == nullptr) {
        return;
    }
    const bool narrow = width() < kInspectorCollapseWidth;
    const bool changed = narrow != compact_;
    compact_ = narrow;
    const int margin = compact_ ? 6 : kContentMargin;
    centralWidget()->layout()->setContentsMargins(margin, 0, margin, 0);
    const int maximum = std::clamp(width() - 400, GuiSettings::min_inspector_width,
                                   GuiSettings::max_inspector_width);
    game_sidebar_->setMaximumWidth(maximum);
    if (compact_ && changed) {
        if (inspector_dock_->isVisible()) {
            settings_.inspector_width = inspector_dock_->width();
        }
        inspector_auto_collapsed_ = true;
        inspector_dock_->hide();
    } else if (width() > kInspectorRestoreWidth && inspector_auto_collapsed_) {
        inspector_auto_collapsed_ = false;
        inspector_dock_->setVisible(inspector_user_visible_);
        resizeDocks({inspector_dock_}, {settings_.inspector_width}, Qt::Horizontal);
    }
    const QSignalBlocker block{inspector_action_};
    inspector_action_->setChecked(!inspector_dock_->isHidden());
}

void MainWindow::save_preferences() {
    if (!settings_.save()) {
        QMessageBox::warning(
            this, tr("Preferences"),
            tr("Settings could not be saved to disk. Changes apply to this session only."));
    }
}

void MainWindow::persist_window_state() {
    settings_.window_geometry = saveGeometry();
    settings_.window_state = saveState(GuiSettings::schema_version);
    settings_.inspector_visible = inspector_user_visible_;
    if (!compact_ && inspector_dock_->isVisible() && inspector_dock_->width() > 0) {
        settings_.inspector_width =
            std::clamp(inspector_dock_->width(), GuiSettings::min_inspector_width,
                       GuiSettings::max_inspector_width);
    }
    save_preferences();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (!closing_ && !maybe_save_changes([this]() { close(); })) {
        event->ignore();
        return;
    }
    if (engine_controller_->is_running()) {
        event->ignore();
        if (!closing_) {
            closing_ = true;
            setEnabled(false);
            restart_engine_when_stopped_ = false;
            session_.pause_clock(now_provider_());
            clock_timer_->stop();
            session_.cancel_search();
            engine_controller_->quit_engine();
        }
        return;
    }
    persist_window_state();
    QMainWindow::closeEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
    update_responsive_layout();
}

void MainWindow::navigate_first() { navigate_to_ply(0); }

void MainWindow::navigate_previous() {
    if (session_.game().current_ply() == 0U) {
        return;
    }
    navigate_to_ply(session_.game().current_ply() - 1U);
}

void MainWindow::navigate_next() {
    if (session_.game().current_ply() >= session_.game().move_count()) {
        return;
    }
    navigate_to_ply(session_.game().current_ply() + 1U);
}

void MainWindow::navigate_last() { navigate_to_ply(session_.game().move_count()); }

void MainWindow::navigate_to_ply(std::size_t ply) {
    if (ply == session_.game().current_ply() || ply > session_.game().move_count()) {
        return;
    }

    session_.clear_queued_search(SearchPurpose::EngineMove);
    session_.clear_queued_search(SearchPurpose::Analysis);
    session_.cancel_search();
    if (engine_controller_ != nullptr &&
        engine_controller_->state() == EngineController::State::Searching) {
        engine_controller_->stop_search();
    }
    if (session_.navigate_to_ply(ply, now_provider_())) {
        position_changed();
        sync_board_from_game();
        request_engine_move_if_needed();
        refresh_analysis_after_position_change();
    }
}

void MainWindow::flip_board() {
    board_bottom_color_ = eng::opposite(board_bottom_color_);
    if (board_widget_ != nullptr) {
        board_widget_->set_orientation(board_bottom_color_);
    }
    if (evaluation_bar_ != nullptr) {
        evaluation_bar_->set_orientation(board_bottom_color_);
    }
    update_player_display();
    statusBar()->showMessage(board_bottom_color_ == eng::Color::White
                                 ? tr("White is at the bottom")
                                 : tr("Black is at the bottom"),
                             kStatusMessageMs);
    QTimer::singleShot(kStatusMessageMs + 50, this, [this]() {
        if (statusBar()->currentMessage().isEmpty()) {
            sync_board_from_game();
        }
    });
}

void MainWindow::resign_game() {
    if (session_.game().status().terminal || !session_.game().is_at_latest_ply()) {
        return;
    }
    const eng::Color resigning_color = session_.config().mode == GameMode::HumanVsEngine
                                           ? session_.human_color()
                                           : session_.game().position().side_to_move();
    const auto choice = QMessageBox::question(
        this, tr("Resign Game"), tr("Resign as %1?").arg(color_name(resigning_color)),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
    if (choice != QMessageBox::Yes || session_.game().status().terminal) {
        return;
    }
    if (engine_controller_ != nullptr &&
        engine_controller_->state() == EngineController::State::Searching) {
        engine_controller_->stop_search();
    }

    session_.clear_queued_search(SearchPurpose::EngineMove);
    session_.cancel_search();
    (void)session_.resign(resigning_color, now_provider_());
    position_changed();
    sync_board_from_game(game_status_text());
}

void MainWindow::start_engine() {
    if (engine_controller_ == nullptr) {
        return;
    }
    apply_settings_to_engine();
    if (engine_to_move()) {
        session_.set_phase(SessionPhase::EngineStarting);
    }
    if (!engine_controller_->start_engine()) {
        sync_board_from_game(
            MainWindow::tr("Engine could not start. %1").arg(engine_controller_->engine_path()));
        return;
    }
    sync_board_from_game(MainWindow::tr("Starting engine."));
    update_engine_actions();
}

void MainWindow::stop_engine() {
    session_.set_analysis_paused(true);
    if (engine_to_move()) {
        session_.pause_clock(now_provider_());
    }

    session_.clear_queued_search(SearchPurpose::EngineMove);
    session_.clear_queued_search(SearchPurpose::Analysis);
    restart_engine_when_stopped_ = false;
    session_.cancel_search();
    if (engine_controller_ != nullptr) {
        engine_controller_->quit_engine();
    }
    sync_board_from_game(MainWindow::tr("Stopping engine."));
    update_engine_actions();
}

void MainWindow::restart_engine() {
    if (engine_controller_ == nullptr) {
        return;
    }
    const bool resume_analysis_after_restart =
        session_.active_search() == SearchPurpose::Analysis ||
        (session_.pending_search() == SearchPurpose::Analysis);

    if (engine_to_move()) {
        session_.queue_search(SearchPurpose::EngineMove);
    } else {
        session_.clear_queued_search(SearchPurpose::EngineMove);
    }
    if (resume_analysis_after_restart && !session_.analysis_paused() && !engine_to_move()) {
        session_.queue_search(SearchPurpose::Analysis);
    } else {
        session_.clear_queued_search(SearchPurpose::Analysis);
    }
    session_.cancel_search();
    if (engine_to_move()) {
        session_.pause_clock(now_provider_());
    }
    restart_engine_when_stopped_ = true;
    if (engine_controller_->is_running()) {
        engine_controller_->quit_engine();
    } else {
        restart_engine_when_stopped_ = false;
        start_engine();
    }
    update_engine_actions();
}

void MainWindow::stop_engine_search() {
    session_.set_analysis_paused(true);
    if (session_.active_search() == SearchPurpose::EngineMove) {
        session_.pause_clock(now_provider_());
    }

    session_.clear_queued_search(SearchPurpose::EngineMove);
    session_.clear_queued_search(SearchPurpose::Analysis);
    session_.cancel_search();
    session_.set_phase(SessionPhase::Idle);
    if (engine_controller_ != nullptr) {
        engine_controller_->stop_search();
    }
    sync_board_from_game(MainWindow::tr("Engine search stopped. %1").arg(game_status_text()));
    update_engine_actions();
}

void MainWindow::toggle_analysis_pause() {
    const bool analysis_active = session_.active_search() == SearchPurpose::Analysis ||
                                 (session_.pending_search() == SearchPurpose::Analysis);
    if (session_.analysis_paused() || !analysis_active) {
        resume_analysis();
    } else {
        pause_analysis();
    }
}

void MainWindow::pause_analysis() {
    flush_search_info();
    session_.set_analysis_paused(true);
    session_.clear_queued_search(SearchPurpose::Analysis);
    if (session_.active_search() == SearchPurpose::Analysis && engine_controller_ != nullptr) {
        session_.cancel_search();
        engine_controller_->stop_search();
    }
    sync_board_from_game(MainWindow::tr("Analysis paused. %1").arg(game_status_text()));
}

void MainWindow::resume_analysis() {
    if (session_.game().status().terminal || engine_to_move()) {
        return;
    }
    show_analysis_tab();
    session_.set_analysis_paused(false);
    refresh_analysis_after_position_change();
}

void MainWindow::open_preferences() {
    PreferencesDialog dialog{settings_, this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const QString previous_engine_path = settings_.engine_path;
    settings_ = dialog.settings();
    (void)apply_application_language(settings_.ui_language);
    const bool saved = settings_.save();
    apply_settings_to_engine();
    if (board_widget_ != nullptr) {
        board_widget_->set_motion_enabled(settings_.motion != GuiSettings::MotionPreference::Off);
    }

    const bool path_changed = previous_engine_path != settings_.engine_path;
    if (!saved) {
        sync_board_from_game(
            tr("Settings could not be saved to disk. Changes apply to this session only."));
    } else if (path_changed && engine_controller_ != nullptr && engine_controller_->is_running()) {
        sync_board_from_game(
            MainWindow::tr("Preferences saved. Restart engine to use the new executable."));
    } else {
        sync_board_from_game(MainWindow::tr("Preferences saved. %1").arg(game_status_text()));
    }
}

void MainWindow::discard_search_for_document() {
    position_changed();
    protected_source_.clear();
    saving_copy_ = false;
    engine_error_.clear();
    game_sidebar_->clear_for_new_game();
    session_.pause_clock(now_provider_());

    session_.clear_queued_search(SearchPurpose::EngineMove);
    session_.clear_queued_search(SearchPurpose::Analysis);
    session_.cancel_search();
    if (engine_controller_ != nullptr &&
        engine_controller_->state() == EngineController::State::Searching) {
        engine_controller_->stop_search();
    }

    update_engine_actions();
}

void MainWindow::new_game() {
    if (!maybe_save_changes([this]() { new_game(); })) {
        return;
    }
    const auto revision = revision_;
    NewGameDialog dialog{settings_.new_game, this};
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    if (!still_current(revision)) {
        return;
    }
    const NewGameConfig config = dialog.config();
    const eng::Color random_color =
        QRandomGenerator::global()->bounded(2) == 0 ? eng::Color::White : eng::Color::Black;
    discard_search_for_document();
    session_.start_new_game(config, random_color);
    settings_.new_game = config;
    save_preferences();
    board_bottom_color_ = session_.board_bottom_color();
    if (board_widget_ != nullptr) {
        board_widget_->set_orientation(board_bottom_color_);
    }
    pgn_path_.clear();

    if (engine_controller_ != nullptr && engine_controller_->is_running()) {
        engine_controller_->new_game();
    }
    if (!session_.is_engine_to_move()) {
        session_.begin_turn(now_provider_());
    }
    sync_board_from_game(tr("New game. %1").arg(game_status_text()));
    request_engine_move_if_needed();
}

void MainWindow::handle_square_clicked(int square_index) {
    const auto square = eng::Square::from_index(square_index);
    if (!square.is_valid()) {
        return;
    }
    if (session_.game().status().terminal) {
        sync_board_from_game();
        return;
    }
    if (!human_can_move()) {
        if (!session_.game().is_at_latest_ply()) {
            sync_board_from_game(MainWindow::tr("Navigate to the final move to continue playing."));
        } else {
            sync_board_from_game((session_.active_search() == SearchPurpose::EngineMove)
                                     ? MainWindow::tr("Engine is thinking.")
                                     : MainWindow::tr("Engine to move."));
        }
        return;
    }

    const auto selected = session_.game().selected_square();
    if (selected == square) {
        session_.game().clear_selection();
        sync_board_from_game();
        return;
    }
    if (selected.has_value() && session_.game().destination_is_legal(square)) {
        handle_move_attempt(*selected, square);
        return;
    }

    if (session_.game().select_square(square)) {
        sync_board_from_game();
        return;
    }

    session_.game().clear_selection();
    sync_board_from_game(MainWindow::tr("Select a legal %1 piece. %2")
                             .arg(color_name(session_.game().position().side_to_move()).toLower(),
                                  game_status_text()));
}

void MainWindow::handle_move_gesture(int from_square_index, int to_square_index) {
    const auto from_square = eng::Square::from_index(from_square_index);
    const auto to_square = eng::Square::from_index(to_square_index);
    if (!from_square.is_valid() || !to_square.is_valid()) {
        return;
    }
    if (session_.game().status().terminal) {
        sync_board_from_game();
        return;
    }
    if (!human_can_move()) {
        if (!session_.game().is_at_latest_ply()) {
            sync_board_from_game(MainWindow::tr("Navigate to the final move to continue playing."));
        } else {
            sync_board_from_game((session_.active_search() == SearchPurpose::EngineMove)
                                     ? MainWindow::tr("Engine is thinking.")
                                     : MainWindow::tr("Engine to move."));
        }
        return;
    }
    handle_move_attempt(from_square, to_square);
}

void MainWindow::handle_move_attempt(eng::Square from_square, eng::Square to_square) {
    auto attempt = session_.try_move(from_square, to_square, now_provider_());
    if (attempt.kind == GuiGameState::MoveAttemptKind::PromotionRequired) {
        const auto promotion = choose_promotion_piece(attempt);
        if (session_.game().status().terminal) {
            return;
        }
        if (!promotion.has_value()) {
            session_.game().clear_selection();
            sync_board_from_game(MainWindow::tr("Promotion cancelled. %1").arg(game_status_text()));
            return;
        }
        attempt = session_.try_move(from_square, to_square, now_provider_(), promotion);
    }

    switch (attempt.kind) {
    case GuiGameState::MoveAttemptKind::Applied:
        position_changed();
        sync_board_from_game();
        request_engine_move_if_needed();
        refresh_analysis_after_position_change();
        return;
    case GuiGameState::MoveAttemptKind::GameOver:
        position_changed();
        sync_board_from_game(MainWindow::tr("Game over. Start a new game to continue."));
        return;
    case GuiGameState::MoveAttemptKind::PromotionRequired:
    case GuiGameState::MoveAttemptKind::Invalid:
        session_.game().clear_selection();
        sync_board_from_game(MainWindow::tr("Illegal move. %1").arg(game_status_text()));
        return;
    }
}

void MainWindow::handle_engine_state_changed() {
    if (closing_) {
        if (engine_controller_->state() == EngineController::State::Failed) {
            QTimer::singleShot(0, this, &QWidget::close);
        }
        return;
    }
    if (engine_controller_ == nullptr) {
        return;
    }
    update_engine_actions();

    const auto state = engine_controller_->state();
    if (game_sidebar_ != nullptr) {
        game_sidebar_->set_engine_state(state);
    }
    if (state == EngineController::State::Stopped &&
        (restart_engine_when_stopped_ || session_.pending_search() != SearchPurpose::None)) {
        restart_engine_when_stopped_ = false;
        QTimer::singleShot(0, this, [this]() {
            if (!closing_) {
                start_engine();
            }
        });
        return;
    }
    if (state == EngineController::State::Ready) {
        if (engine_to_move() || session_.pending_search() != SearchPurpose::Analysis) {
            request_engine_move_if_needed();
        } else {
            session_.clear_queued_search(SearchPurpose::Analysis);
            start_analysis_for_current_position();
        }
    } else if (state == EngineController::State::Failed) {
        if (engine_to_move()) {
            session_.pause_clock(now_provider_());
        }

        session_.clear_queued_search(SearchPurpose::EngineMove);
        session_.clear_queued_search(SearchPurpose::Analysis);
        restart_engine_when_stopped_ = false;
        session_.cancel_search();
    }
    sync_board_from_game();
}

void MainWindow::position_changed() {
    ++revision_;
    // A move attempt may flag the clock before the next timer tick.
    if (session_.game().status().terminal &&
        engine_controller_->state() == EngineController::State::Searching) {
        engine_controller_->stop_search();
    }
    info_timer_->stop();
    queued_info_.clear();
    recent_samples_.clear();
    evaluation_bar_->reset_to_neutral();
    game_sidebar_->clear_position();
}

void MainWindow::handle_engine_search_info(const EngineController::SearchInfo& info) {
    if (session_.active_search() != SearchPurpose::Analysis || session_.analysis_paused() ||
        engine_controller_->state() != EngineController::State::Searching || info.multipv < 1 ||
        info.multipv > settings_.multi_pv) {
        return;
    }
    if (info.multipv == 1 && session_.search_side()) {
        const auto display =
            gui::evaluation_display_from_search_info(info, *session_.search_side());
        if (display.has_graph_score) {
            if (recent_samples_.size() == 160) {
                recent_samples_.removeFirst();
            }
            recent_samples_.append(display.graph_score_cp);
        }
    }
    queued_info_.insert(info.multipv, info);
    if (!info_timer_->isActive()) {
        info_timer_->start();
    }
}

void MainWindow::flush_search_info() {
    const auto pending = std::exchange(queued_info_, {});
    const auto samples = std::exchange(recent_samples_, {});
    if (session_.active_search() != SearchPurpose::Analysis || session_.analysis_paused() ||
        !session_.search_side()) {
        return;
    }
    game_sidebar_->append_samples(samples);
    for (auto info : pending) {
        const auto side = *session_.search_side();
        if (info.multipv == 1) {
            evaluation_bar_->set_evaluation(gui::evaluation_display_from_search_info(info, side));
        }
        info.pv = principal_variation(session_.game().position(), info.pv);
        game_sidebar_->record_search_info(info, side);
    }
}

void MainWindow::handle_engine_event(const QString& event_type, const QString& detail) {
    if (closing_ && event_type == QStringLiteral("finished")) {
        QTimer::singleShot(0, this, &QWidget::close);
        return;
    }
    if (game_sidebar_ != nullptr) {
        game_sidebar_->append_engine_event(event_type, detail);
    }
}

void MainWindow::handle_engine_bestmove(const QString& notation) {
    if (session_.active_search() == SearchPurpose::Analysis) {
        flush_search_info();
    }
    if (session_.consume_search_result() != SearchPurpose::EngineMove) {
        return;
    }

    session_.clear_queued_search(SearchPurpose::EngineMove);
    if (notation == QStringLiteral("0000")) {
        session_.pause_clock(now_provider_());
        session_.set_phase(SessionPhase::Idle);
        sync_board_from_game(
            MainWindow::tr("Engine returned no legal move. %1").arg(game_status_text()));
        return;
    }

    const auto parsed =
        eng::move_from_uci(session_.game().position(), notation.toLower().toStdString());
    if (!parsed.has_value()) {
        session_.pause_clock(now_provider_());
        session_.set_phase(SessionPhase::Idle);
        sync_board_from_game(MainWindow::tr("Engine returned illegal bestmove %1. %2")
                                 .arg(notation, game_status_text()));
        return;
    }

    const std::optional<eng::PieceType> promotion =
        parsed->is_promotion() ? std::optional<eng::PieceType>{parsed->promotion_piece()}
                               : std::nullopt;
    const auto attempt =
        session_.try_move(parsed->from(), parsed->to(), now_provider_(), promotion);
    if (attempt.kind != GuiGameState::MoveAttemptKind::Applied) {
        if (session_.game().status().terminal) {
            position_changed();
        }
        sync_board_from_game(MainWindow::tr("Engine move %1 could not be applied. %2")
                                 .arg(notation, game_status_text()));
        return;
    }
    position_changed();
    sync_board_from_game(MainWindow::tr("Engine played %1. %2").arg(notation, game_status_text()));
    refresh_analysis_after_position_change();
}

void MainWindow::request_engine_move_if_needed() {
    if (session_.phase() == SessionPhase::Idle) {
        return;
    }
    if (session_.config().mode != GameSidebar::PlayMode::HumanVsEngine ||
        !session_.game().is_at_latest_ply() || session_.game().status().terminal ||
        !engine_to_move()) {
        session_.clear_queued_search(SearchPurpose::EngineMove);
        return;
    }
    if (session_.active_search() == SearchPurpose::EngineMove) {
        return;
    }
    if (engine_controller_ == nullptr) {
        return;
    }

    const auto state = engine_controller_->state();
    if (state == EngineController::State::Ready) {
        start_engine_search_for_current_position();
        return;
    }
    if (state == EngineController::State::Stopped || state == EngineController::State::Failed) {
        session_.queue_search(SearchPurpose::EngineMove);
        session_.pause_clock(now_provider_());
        start_engine();
        return;
    }
    if (state == EngineController::State::Starting) {
        session_.queue_search(SearchPurpose::EngineMove);
        session_.pause_clock(now_provider_());
        return;
    }
    if (state == EngineController::State::Searching || state == EngineController::State::Stopping) {
        session_.pause_clock(now_provider_());
        session_.queue_search(SearchPurpose::EngineMove);
        if (session_.active_search() == SearchPurpose::Analysis &&
            state == EngineController::State::Searching) {
            session_.cancel_search();
            engine_controller_->stop_search();
        }
    }
}

void MainWindow::start_engine_search_for_current_position() {
    if (engine_controller_ == nullptr || session_.game().status().terminal || !engine_to_move()) {
        return;
    }

    const QString fen = QString::fromStdString(session_.game().position().to_fen());
    if (!engine_controller_->set_position_fen(fen)) {
        session_.pause_clock(now_provider_());
        sync_board_from_game(MainWindow::tr("Engine is not ready for a position update."));
        return;
    }
    const auto now = now_provider_();
    session_.begin_turn(now);
    const TimeControl time_control = session_.config().time_control;
    if (game_sidebar_ != nullptr) {
        game_sidebar_->begin_search(
            time_control.enabled ? tr("clock-managed engine move")
                                 : tr("engine move %1 ms").arg(settings_.engine_move_time_ms));
    }
    if (evaluation_bar_ != nullptr) {
        evaluation_bar_->reset_to_neutral();
    }
    const bool search_started =
        time_control.enabled ? engine_controller_->go_clock(
                                   session_.clock().remaining(eng::Color::White, now).count(),
                                   session_.clock().remaining(eng::Color::Black, now).count(),
                                   time_control.increment.count(), time_control.increment.count())
                             : engine_controller_->go_movetime(settings_.engine_move_time_ms);
    if (!search_started) {
        session_.pause_clock(now);
        sync_board_from_game(MainWindow::tr("Engine search could not start."));
        return;
    }
    session_.begin_search(SearchPurpose::EngineMove, session_.game().position().side_to_move());

    session_.clear_queued_search(SearchPurpose::EngineMove);
    sync_board_from_game(time_control.enabled
                             ? tr("Engine is thinking on the game clock.")
                             : tr("Engine thinking for %1 ms.").arg(settings_.engine_move_time_ms));
    update_engine_actions();
}

void MainWindow::start_analysis_for_current_position() {
    if (engine_controller_ == nullptr || session_.analysis_paused() ||
        session_.game().status().terminal ||
        (session_.game().is_at_latest_ply() && engine_to_move())) {
        return;
    }

    const QString fen = QString::fromStdString(session_.game().position().to_fen());
    if (!engine_controller_->set_position_fen(fen)) {
        sync_board_from_game(MainWindow::tr("Engine is not ready for analysis."));
        return;
    }
    queued_info_.clear();
    recent_samples_.clear();
    if (game_sidebar_ != nullptr) {
        game_sidebar_->begin_search(MainWindow::tr("continuous analysis"));
    }
    if (evaluation_bar_ != nullptr) {
        evaluation_bar_->reset_to_neutral();
    }
    if (!engine_controller_->go_infinite()) {
        sync_board_from_game(MainWindow::tr("Engine analysis could not start."));
        return;
    }
    session_.begin_search(SearchPurpose::Analysis, session_.game().position().side_to_move());
    session_.clear_queued_search(SearchPurpose::Analysis);
    sync_board_from_game(MainWindow::tr("Analyzing current position."));
    update_engine_actions();
}

void MainWindow::refresh_analysis_after_position_change() {
    if (session_.analysis_paused() || session_.game().status().terminal) {
        session_.clear_queued_search(SearchPurpose::Analysis);
        if (session_.active_search() == SearchPurpose::Analysis && engine_controller_ != nullptr) {
            session_.cancel_search();
            engine_controller_->stop_search();
        }
        return;
    }
    if (session_.config().mode == GameSidebar::PlayMode::HumanVsEngine && engine_to_move()) {
        return;
    }
    request_analysis_for_current_position();
}

void MainWindow::request_analysis_for_current_position() {
    if (engine_controller_ == nullptr || session_.analysis_paused() ||
        session_.game().status().terminal) {
        session_.clear_queued_search(SearchPurpose::Analysis);
        return;
    }

    const auto state = engine_controller_->state();
    if (state == EngineController::State::Ready) {
        start_analysis_for_current_position();
        return;
    }
    if (state == EngineController::State::Stopped || state == EngineController::State::Failed) {
        session_.queue_search(SearchPurpose::Analysis);
        start_engine();
        return;
    }
    if (state == EngineController::State::Starting) {
        session_.queue_search(SearchPurpose::Analysis);
        sync_board_from_game(MainWindow::tr("Analysis queued until engine is ready."));
        return;
    }
    if (state == EngineController::State::Searching || state == EngineController::State::Stopping) {
        session_.queue_search(SearchPurpose::Analysis);
        if (session_.active_search() == SearchPurpose::Analysis &&
            state == EngineController::State::Searching) {
            session_.cancel_search();
            engine_controller_->stop_search();
        }
    }
}

bool MainWindow::human_can_move() const {
    if (session_.game().status().terminal) {
        return false;
    }
    if (session_.config().mode != GameSidebar::PlayMode::HumanVsEngine) {
        return session_.game().is_at_latest_ply();
    }
    return session_.game().is_at_latest_ply() &&
           !(session_.active_search() == SearchPurpose::EngineMove) && !engine_to_move();
}

bool MainWindow::engine_to_move() const noexcept {
    return session_.game().is_at_latest_ply() && session_.is_engine_to_move();
}

std::optional<eng::PieceType>
MainWindow::choose_promotion_piece(const GuiGameState::MoveAttempt& attempt) {
    QDialog dialog{this};
    dialog.setObjectName(QStringLiteral("promotionDialog"));
    dialog.setWindowTitle(tr("Promote Pawn"));
    dialog.setWindowModality(Qt::WindowModal);
    QVBoxLayout layout{&dialog};
    QLabel heading{tr("Choose promotion piece")};
    layout.addWidget(&heading);
    QHBoxLayout choices;
    layout.addLayout(&choices);
    std::optional<eng::PieceType> chosen;
    const auto side = session_.game().position().side_to_move();
    for (std::size_t i = 0; i < attempt.promotion_count; ++i) {
        const auto piece = attempt.promotion_pieces[i];
        auto* button = new QToolButton(&dialog); // NOLINT(cppcoreguidelines-owning-memory)
        button->setText(promotion_name(piece));
        button->setAccessibleName(button->text());
        button->setIcon(QIcon(board_widget_->piece_image(eng::Piece::make(side, piece), 52)));
        button->setIconSize(QSize{52, 52});
        button->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
        button->setFocusPolicy(Qt::StrongFocus);
        choices.addWidget(button);
        connect(button, &QToolButton::clicked, &dialog, [&dialog, &chosen, piece]() {
            chosen = piece;
            dialog.accept();
        });
        if (piece == eng::PieceType::Queen) {
            button->setFocus();
        }
        auto* enter = new QShortcut(QKeySequence{Qt::Key_Return},
                                    button); // NOLINT(cppcoreguidelines-owning-memory)
        enter->setContext(Qt::WidgetShortcut);
        connect(enter, &QShortcut::activated, button, &QToolButton::click);
    }
    QDialogButtonBox cancel{QDialogButtonBox::Cancel};
    cancel.button(QDialogButtonBox::Cancel)->setAutoDefault(false);
    connect(&cancel, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout.addWidget(&cancel);
    connect(clock_timer_, &QTimer::timeout, &dialog, [this, &dialog]() {
        if (session_.game().status().terminal) {
            dialog.reject();
        }
    });
    if (dialog.exec() != QDialog::Accepted || session_.game().status().terminal) {
        return {};
    }
    return chosen;
}

void MainWindow::sync_board_from_game(const QString& status_override) {
    if (board_widget_ == nullptr) {
        return;
    }

    board_area_->show_evaluation(
        !session_.game().status().terminal && !engine_to_move() &&
        (!session_.analysis_paused() || evaluation_bar_->evaluation().has_value));
    board_widget_->set_playable(human_can_move());
    if (session_.clock().is_running() && !session_.game().status().terminal) {
        if (!clock_timer_->isActive()) {
            clock_timer_->start();
        }
    } else {
        clock_timer_->stop();
    }
    board_widget_->set_position(session_.game().position());
    board_widget_->set_active_side(session_.game().position().side_to_move());
    board_widget_->set_last_move(session_.game().last_move());
    board_widget_->set_selected_square(session_.game().selected_square());
    board_widget_->set_legal_destinations(session_.game().legal_destinations());
    board_widget_->set_check_square(session_.game().check_square());
    if (evaluation_bar_ != nullptr) {
        evaluation_bar_->set_orientation(board_bottom_color_);
    }
    const auto status_kind = session_.game().status().kind;
    if (status_kind != announced_status_) {
        announced_status_ = status_kind;
        if (status_kind == GuiGameState::StatusKind::Check || session_.game().status().terminal) {
            QAccessibleAnnouncementEvent announcement{this, game_status_text()};
            QAccessible::updateAccessibility(&announcement);
        }
    }
    const QString game_text = game_status_text();
    QString notice = status_override;
    if (notice.isEmpty()) {
        if (engine_controller_->state() == EngineController::State::Failed &&
            !engine_error_.isEmpty()) {
            notice = tr("Engine error: %1").arg(engine_error_);
        } else if (!session_.game().is_at_latest_ply()) {
            notice = tr("Review · %1 of %2 · Return to the last move to play")
                         .arg(session_.game().current_ply())
                         .arg(session_.game().move_count());
        } else if (session_.game().selected_square()) {
            notice = tr("Choose a destination · Esc to cancel");
        } else if (session_.active_search() == SearchPurpose::Analysis) {
            notice = tr("Analyzing current position.");
        } else if (saving_copy_) {
            notice = tr("Main line only. Save a copy to preserve the original annotations.");
        } else if (session_.game().move_count() == 0 && !session_.game().status().terminal) {
            notice = tr("Arrow keys to move · Space to select · Esc to cancel");
        } else {
            notice = game_text;
        }
    }
    statusBar()->showMessage(notice);
    if (game_sidebar_ != nullptr) {
        update_player_display();
        if (displayed_revision_ != revision_) {
            game_sidebar_->set_game_state(session_.game());
            displayed_revision_ = revision_;
        }
        game_sidebar_->set_game_snapshot(GameSidebar::GameSnapshot{
            .play_mode = session_.config().mode,
            .game_status = game_text,
            .awaiting_engine_move = (session_.active_search() == SearchPurpose::EngineMove),
            .engine_to_move = engine_to_move(),
            .terminal = session_.game().status().terminal,
        });
    }
    const QString document_name =
        pgn_path_.isEmpty() ? tr("Untitled") : QFileInfo{pgn_path_}.fileName();
    setWindowTitle(tr("%1 — LocalChessEngine[*]").arg(document_name));
    setWindowModified(session_.is_modified());
    update_engine_actions();
    update_pgn_actions();
}

void MainWindow::update_player_display() {
    if (board_area_ == nullptr) {
        return;
    }
    const auto& game = session_.game();
    for (const auto side : {eng::Color::White, eng::Color::Black}) {
        const auto tag = game.player_name(side);
        QString name = color_name(side);
        if (session_.config().mode == GameMode::HumanVsEngine) {
            name = side == session_.human_color() ? tr("You") : tr("LocalChessEngine");
        } else if (!tag.empty() && tag != "?" && tag != "White" && tag != "Black") {
            name = QString::fromUtf8(tag.data(),
                                     static_cast<qsizetype>(std::min<std::size_t>(tag.size(), 512)))
                       .simplified();
        }
        const bool active = !game.status().terminal && game.position().side_to_move() == side;
        const QString turn = active
                                 ? (game.status().kind == GuiGameState::StatusKind::Check
                                        ? tr("Check")
                                        : (game.is_at_latest_ply() ? tr("To move") : tr("Review")))
                                 : QString{};
        board_area_->set_player(side == board_bottom_color_, side, name, format_clock(side), turn);
    }
}

QString MainWindow::format_clock(eng::Color color) const {
    if (!session_.config().time_control.enabled) {
        return {};
    }
    const auto remaining = session_.clock().remaining(color, now_provider_());
    const qint64 total_ms = std::max<qint64>(0, remaining.count());
    const qint64 total_seconds = total_ms / kMillisecondsPerSecond;
    const qint64 minutes = total_seconds / kSecondsPerMinute;
    const qint64 seconds = total_seconds % kSecondsPerMinute;
    if (total_ms < kDetailedClockThresholdMs) {
        return QStringLiteral("%1:%2.%3")
            .arg(minutes)
            .arg(seconds, 2, kDecimalBase, QLatin1Char('0'))
            .arg((total_ms % kMillisecondsPerSecond) / kMillisecondsPerTenth);
    }
    return QStringLiteral("%1:%2").arg(minutes).arg(seconds, 2, kDecimalBase, QLatin1Char('0'));
}

void MainWindow::refresh_clock() {
    if (!session_.clock().is_running() || session_.game().status().terminal) {
        clock_timer_->stop();
        return;
    }
    const auto now = now_provider_();
    if (const auto flagged = session_.clock().flagged_color(now); flagged.has_value()) {
        if (engine_controller_ != nullptr &&
            engine_controller_->state() == EngineController::State::Searching) {
            engine_controller_->stop_search();
        }

        session_.clear_queued_search(SearchPurpose::EngineMove);
        session_.cancel_search();
        (void)session_.declare_timeout(*flagged, now);
        position_changed();
        sync_board_from_game(game_status_text());
        return;
    }
    update_player_display();
}

QString MainWindow::game_status_text() const {
    const auto& status = session_.game().status();
    const auto side = status.side_to_move;
    switch (status.kind) {
    case GuiGameState::StatusKind::Playing:
        return side == eng::Color::White ? tr("White to move") : tr("Black to move");
    case GuiGameState::StatusKind::Check:
        return tr("%1 to move - check").arg(color_name(status.side_to_move));
    case GuiGameState::StatusKind::Checkmate:
        return tr("Checkmate. %1 wins.").arg(color_name(status.winner));
    case GuiGameState::StatusKind::Stalemate:
        return tr("Draw by stalemate.");
    case GuiGameState::StatusKind::DrawFiftyMove:
        return tr("Draw by 50-move rule.");
    case GuiGameState::StatusKind::DrawRepetition:
        return tr("Draw by threefold repetition.");
    case GuiGameState::StatusKind::DrawInsufficientMaterial:
        return tr("Draw by insufficient material.");
    case GuiGameState::StatusKind::Timeout:
        if (status.winner == eng::Color::None) {
            return tr("Time forfeit. %1").arg(tr("Draw by insufficient material."));
        }
        return tr("Time forfeit. %1 wins.").arg(color_name(status.winner));
    case GuiGameState::StatusKind::Resignation:
        if (status.winner == eng::Color::None) {
            return tr("Game drawn.");
        }
        return tr("Resignation. %1 wins.").arg(color_name(status.winner));
    case GuiGameState::StatusKind::Adjudicated:
        return status.winner == eng::Color::None ? tr("Game drawn.")
                                                 : tr("%1 wins.").arg(color_name(status.winner));
    }
    return MainWindow::tr("Ready");
}

QString MainWindow::default_engine_path() {
    const QString executable_name = QStringLiteral("localchessengine");
    const QDir app_dir{QCoreApplication::applicationDirPath()};
    QStringList candidates;
    candidates.push_back(app_dir.absoluteFilePath(executable_name));

    QDir build_dir = app_dir;
    if (build_dir.dirName() == QStringLiteral("gui") && build_dir.cdUp()) {
        candidates.push_back(
            build_dir.absoluteFilePath(QStringLiteral("engine/%1").arg(executable_name)));
    }

    QDir bundle_build_dir = app_dir;
    for (int index = 0; index < kBundleBuildDirUpLevels; ++index) {
        if (!bundle_build_dir.cdUp()) {
            break;
        }
    }
    candidates.push_back(
        bundle_build_dir.absoluteFilePath(QStringLiteral("engine/%1").arg(executable_name)));

    candidates.push_back(QDir::current().absoluteFilePath(
        QStringLiteral("build/debug/engine/%1").arg(executable_name)));
    candidates.push_back(QDir::current().absoluteFilePath(
        QStringLiteral("build/release/engine/%1").arg(executable_name)));

    for (const auto& candidate : candidates) {
        const QFileInfo info{candidate};
        if (info.exists() && info.isFile() && info.isExecutable()) {
            return info.absoluteFilePath();
        }
    }
    return candidates.isEmpty() ? QString{} : candidates.front();
}

EngineController::EngineOptions
MainWindow::engine_options_from_settings(const GuiSettings& settings) {
    return EngineController::EngineOptions{
        .hash_mb = settings.hash_mb,
        .threads = settings.threads,
        .multi_pv = settings.multi_pv,
        .move_overhead_ms = settings.move_overhead_ms,
        .use_nnue = settings.use_nnue,
        .eval_file = settings.eval_file,
        .nnue_backend = settings.nnue_backend_uci_name(),
    };
}

void MainWindow::apply_settings_to_engine() {
    if (engine_controller_ == nullptr) {
        return;
    }
    engine_controller_->set_engine_path(settings_.engine_path);
    engine_controller_->set_engine_options(engine_options_from_settings(settings_));
}

void MainWindow::update_engine_actions() {
    if (engine_controller_ == nullptr) {
        return;
    }
    const auto state = engine_controller_->state();
    const bool stopped =
        state == EngineController::State::Stopped || state == EngineController::State::Failed;
    const bool running =
        state == EngineController::State::Starting || state == EngineController::State::Ready ||
        state == EngineController::State::Searching || state == EngineController::State::Stopping;

    if (start_engine_action_ != nullptr) {
        start_engine_action_->setEnabled(stopped);
    }
    const bool can_toggle_analysis = !session_.game().status().terminal && !engine_to_move();
    const bool analysis_active = session_.active_search() == SearchPurpose::Analysis ||
                                 (session_.pending_search() == SearchPurpose::Analysis);
    if (analysis_toggle_action_ != nullptr) {
        analysis_toggle_action_->setEnabled(can_toggle_analysis);
        const auto caption = analysis_active ? tr("&Pause Analysis") : tr("&Analyze");
        if (analysis_toggle_action_->text() != caption) {
            analysis_toggle_action_->setText(caption);
            analysis_toggle_action_->setIcon(
                analysis_active ? QIcon::fromTheme(QStringLiteral("pause.circle"),
                                                   style()->standardIcon(QStyle::SP_MediaPause))
                                : QIcon::fromTheme(QStringLiteral("chart.xyaxis.line"),
                                                   style()->standardIcon(QStyle::SP_MediaPlay)));
        }
    }
    if (stop_search_action_ != nullptr) {
        stop_search_action_->setEnabled(state == EngineController::State::Searching ||
                                        state == EngineController::State::Stopping);
    }
    if (stop_engine_action_ != nullptr) {
        stop_engine_action_->setEnabled(running);
    }
    if (restart_engine_action_ != nullptr) {
        restart_engine_action_->setEnabled(true);
    }
    if (resign_action_ != nullptr) {
        resign_action_->setEnabled(session_.game().is_at_latest_ply() &&
                                   !session_.game().status().terminal &&
                                   session_.game().move_count() > 0U);
    }
    if (game_sidebar_ != nullptr) {
        game_sidebar_->set_engine_state(state);
    }
}

void MainWindow::update_pgn_actions() {
    if (save_pgn_action_ != nullptr) {
        save_pgn_action_->setEnabled(!document_busy_);
    }
    if (save_pgn_as_action_ != nullptr) {
        save_pgn_as_action_->setEnabled(!document_busy_);
    }
    if (first_move_action_ != nullptr) {
        first_move_action_->setEnabled(session_.game().current_ply() > 0U);
    }
    if (previous_move_action_ != nullptr) {
        previous_move_action_->setEnabled(session_.game().current_ply() > 0U);
    }
    if (next_move_action_ != nullptr) {
        next_move_action_->setEnabled(session_.game().current_ply() < session_.game().move_count());
    }
    if (last_move_action_ != nullptr) {
        last_move_action_->setEnabled(session_.game().current_ply() < session_.game().move_count());
    }
}
