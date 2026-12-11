#ifndef GUI_MAIN_WINDOW_HPP
#define GUI_MAIN_WINDOW_HPP

#include "app_settings.hpp"
#include "engine_controller.hpp"
#include "game_session_controller.hpp"
#include "game_sidebar.hpp"

#include <QMainWindow>
#include <QMap>
#include <QString>
#include <QThreadPool>

#include <cstdint>
#include <functional>
#include <optional>

class QAction;
class BoardWidget;
class BoardViewport;
class QCloseEvent;
class QDockWidget;
class QMenu;
class QLabel;
class QResizeEvent;
class QToolBar;
class QTimer;
class EvaluationBarWidget;
class GameSidebar;

class MainWindow final : public QMainWindow {
    Q_OBJECT

  public:
    enum class FileOperation { Open, Save };
    using PgnPicker = std::function<QString(FileOperation, const QString&)>;
    using NowProvider = std::function<GameClock::TimePoint()>;
    explicit MainWindow(QWidget* parent = nullptr);
    explicit MainWindow(const GuiSettings& settings, QWidget* parent = nullptr,
                        NowProvider now_provider = GameClock::Clock::now, PgnPicker picker = {});
    ~MainWindow() override;
    MainWindow(const MainWindow&) = delete;
    MainWindow& operator=(const MainWindow&) = delete;
    MainWindow(MainWindow&&) = delete;
    MainWindow& operator=(MainWindow&&) = delete;

    [[nodiscard]] static bool save_widget_snapshot(QWidget* widget, const QString& path);
    [[nodiscard]] bool save_board_snapshot(const QString& path) const;
    [[nodiscard]] bool save_window_snapshot(const QString& path);
    void resume_analysis();
    [[nodiscard]] const GameSessionController& session() const noexcept { return session_; }

  protected:
    void closeEvent(QCloseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;

  private:
    void create_engine_controller();
    void create_menus();
    void retranslate_ui();
    void create_toolbar();
    void create_central_area();
    void create_inspector();
    void update_responsive_layout();
    void persist_window_state();
    void new_game();
    [[nodiscard]] QString choose_pgn(FileOperation operation, const QString& suggested);
    void open_pgn();
    void load_fen();
    using Continuation = std::function<void()>;
    void save_pgn(Continuation after = {});
    void save_pgn_as(Continuation after = {});
    void save_pgn_to_path(const QString& path, Continuation after);
    [[nodiscard]] bool maybe_save_changes(Continuation after);
    void set_document_busy(bool busy);
    void position_changed();
    [[nodiscard]] bool still_current(std::uint64_t revision);
    void save_preferences();
    void navigate_first();
    void navigate_to_ply(std::size_t ply);
    void navigate_previous();
    void navigate_next();
    void navigate_last();
    void flip_board();
    void resign_game();
    void start_engine();
    void stop_engine();
    void restart_engine();
    void stop_engine_search();
    void toggle_analysis_pause();
    void pause_analysis();
    void open_preferences();
    void discard_search_for_document();
    void handle_square_clicked(int square_index);
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    void handle_move_gesture(int from_square_index, int to_square_index);
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    void handle_move_attempt(eng::Square from_square, eng::Square to_square);
    void handle_engine_state_changed();
    void handle_engine_search_info(const EngineController::SearchInfo& info);
    void handle_engine_event(const QString& event_type, const QString& detail);
    void handle_engine_bestmove(const QString& notation);
    void request_engine_move_if_needed();
    void start_engine_search_for_current_position();
    void start_analysis_for_current_position();
    void refresh_analysis_after_position_change();
    void request_analysis_for_current_position();
    [[nodiscard]] bool human_can_move() const;
    [[nodiscard]] bool engine_to_move() const noexcept;
    [[nodiscard]] std::optional<eng::PieceType>
    choose_promotion_piece(const GuiGameState::MoveAttempt& attempt);
    void sync_board_from_game(const QString& status_override = {});
    void update_player_display();
    void refresh_clock();
    [[nodiscard]] QString format_clock(eng::Color color) const;
    [[nodiscard]] QString game_status_text() const;
    [[nodiscard]] static QString default_engine_path();
    [[nodiscard]] static EngineController::EngineOptions
    engine_options_from_settings(const GuiSettings& settings);
    void apply_settings_to_engine();
    void update_engine_actions();
    void update_pgn_actions();
    void flush_search_info();
    void toggle_inspector(bool visible);
    void show_analysis_tab();
    void show_about_dialog();
    void show_license_dialog();

    BoardWidget* board_widget_{nullptr};
    BoardViewport* board_area_{nullptr};
    EvaluationBarWidget* evaluation_bar_{nullptr};
    GameSidebar* game_sidebar_{nullptr};
    QDockWidget* inspector_dock_{nullptr};
    QToolBar* main_toolbar_{nullptr};
    QTimer* info_timer_{nullptr};
    QMap<int, EngineController::SearchInfo> queued_info_;
    QList<int> recent_samples_;
    QTimer* clock_timer_{nullptr};
    QMenu* view_menu_{nullptr};
    EngineController* engine_controller_{nullptr};
    QAction* new_game_action_{nullptr};
    QAction* open_pgn_action_{nullptr};
    QAction* load_fen_action_{nullptr};
    QAction* save_pgn_action_{nullptr};
    QAction* save_pgn_as_action_{nullptr};
    QAction* first_move_action_{nullptr};
    QAction* previous_move_action_{nullptr};
    QAction* next_move_action_{nullptr};
    QAction* last_move_action_{nullptr};
    QAction* start_engine_action_{nullptr};
    QAction* analysis_toggle_action_{nullptr};
    QAction* stop_search_action_{nullptr};
    QAction* stop_engine_action_{nullptr};
    QAction* restart_engine_action_{nullptr};
    QAction* preferences_action_{nullptr};
    QAction* flip_board_action_{nullptr};
    QAction* inspector_action_{nullptr};
    QAction* resign_action_{nullptr};
    GuiSettings settings_;
    NowProvider now_provider_;
    PgnPicker pgn_picker_;
    GameSessionController session_;
    QString pgn_path_;
    QString protected_source_;
    QString engine_error_;
    bool saving_copy_{false};
    bool document_busy_{false};
    std::uint64_t revision_{0};
    std::optional<std::uint64_t> displayed_revision_;
    bool restart_engine_when_stopped_{false};
    eng::Color board_bottom_color_{eng::Color::White};
    bool inspector_user_visible_{true};
    bool closing_{false};
    bool compact_{false};
    bool inspector_auto_collapsed_{false};
    GuiGameState::StatusKind announced_status_{GuiGameState::StatusKind::Playing};
    // Last member so outstanding jobs finish before their result receiver is destroyed.
    QThreadPool documents_;
};

#endif // GUI_MAIN_WINDOW_HPP
