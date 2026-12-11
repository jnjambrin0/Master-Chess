#ifndef GUI_GAME_SIDEBAR_HPP
#define GUI_GAME_SIDEBAR_HPP

#include "engine_controller.hpp"
#include "game_session.hpp"

#include <eng/types.hpp>

#include <QString>
#include <QWidget>

#include <cstdint>

class QAction;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QTableView;
class QTabWidget;
class EngineInfoPanel;
class GuiGameState;
class MoveListModel;

class GameSidebar final : public QWidget {
    Q_OBJECT

  public:
    using PlayMode = GameMode;

    struct GameSnapshot {
        PlayMode play_mode{PlayMode::HumanVsHuman};
        QString game_status;
        bool awaiting_engine_move{false};
        bool engine_to_move{false};
        bool terminal{false};
    };

    explicit GameSidebar(QWidget* parent = nullptr);
    ~GameSidebar() override = default;
    GameSidebar(const GameSidebar&) = delete;
    GameSidebar& operator=(const GameSidebar&) = delete;
    GameSidebar(GameSidebar&&) = delete;
    GameSidebar& operator=(GameSidebar&&) = delete;

    void set_navigation_actions(QAction* first, QAction* previous, QAction* next, QAction* last);
    void set_analysis_action(QAction* action);
    void show_analysis();
    void clear_position();
    void set_game_state(const GuiGameState& game);
    void set_game_snapshot(const GameSnapshot& snapshot);
    void clear_for_new_game();
    void begin_search(const QString& label);
    void set_engine_state(EngineController::State state);
    void append_samples(const QList<int>& samples);
    void record_search_info(const EngineController::SearchInfo& info, eng::Color side_to_move);
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    void append_engine_event(const QString& event_type, const QString& detail);

  signals:
    void plyNavigationRequested(qulonglong ply);

  protected:
    void changeEvent(QEvent* event) override;

  private:
    QWidget* create_simple_page();
    void add_navigation_button(QAction* action, const QString& text);
    [[nodiscard]] static QString mode_text(PlayMode mode);
    [[nodiscard]] static QString snapshot_detail(const GameSnapshot& snapshot);

    QTabWidget* tabs_{nullptr};
    QPushButton* return_button_{nullptr};
    QLabel* empty_hint_{nullptr};
    QLabel* game_status_value_{nullptr};
    QLabel* game_detail_value_{nullptr};
    QHBoxLayout* navigation_layout_{nullptr};
    MoveListModel* move_model_{nullptr};
    QTableView* move_table_{nullptr};
    EngineInfoPanel* advanced_panel_{nullptr};
};

#endif // GUI_GAME_SIDEBAR_HPP
