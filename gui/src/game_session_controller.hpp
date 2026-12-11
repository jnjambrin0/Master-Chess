#ifndef GUI_GAME_SESSION_CONTROLLER_HPP
#define GUI_GAME_SESSION_CONTROLLER_HPP

#include "game_session.hpp"
#include "game_state.hpp"

#include <string>

enum class SearchPurpose : std::uint8_t { None, Analysis, EngineMove };

class GameSessionController final {
  public:
    GameSessionController();

    void start_new_game(const NewGameConfig& config,
                        eng::Color resolved_random_color = eng::Color::White);
    void load_position(const eng::Position& position);
    [[nodiscard]] bool load_pgn(const gui::pgn::Game& game, std::string path);
    void begin_turn(GameClock::TimePoint now);
    [[nodiscard]] GuiGameState::MoveAttempt try_move(eng::Square from_square, eng::Square to_square,
                                                     GameClock::TimePoint now,
                                                     std::optional<eng::PieceType> promotion = {});
    [[nodiscard]] bool move_applied(GameClock::TimePoint now);
    void pause_clock(GameClock::TimePoint now);
    [[nodiscard]] bool navigate_to_ply(std::size_t ply, GameClock::TimePoint now);
    [[nodiscard]] bool resign(eng::Color color, GameClock::TimePoint now);
    [[nodiscard]] bool declare_timeout(eng::Color color, GameClock::TimePoint now);
    void mark_saved(std::string path);
    void queue_search(SearchPurpose purpose);
    void clear_queued_search(SearchPurpose purpose);
    void begin_search(SearchPurpose purpose, eng::Color side);
    void cancel_search();
    [[nodiscard]] SearchPurpose consume_search_result();
    void set_analysis_paused(bool paused) noexcept { analysis_paused_ = paused; }
    [[nodiscard]] bool analysis_paused() const noexcept { return analysis_paused_; }
    [[nodiscard]] SearchPurpose active_search() const noexcept { return active_search_; }
    [[nodiscard]] SearchPurpose pending_search() const noexcept { return pending_search_; }
    [[nodiscard]] std::optional<eng::Color> search_side() const noexcept { return search_side_; }
    void mark_modified() noexcept { modified_ = true; }
    void set_phase(SessionPhase phase) noexcept { phase_ = phase; }

    [[nodiscard]] GuiGameState& game() noexcept { return game_; }
    [[nodiscard]] const GuiGameState& game() const noexcept { return game_; }
    [[nodiscard]] GameClock& clock() noexcept { return clock_; }
    [[nodiscard]] const GameClock& clock() const noexcept { return clock_; }
    [[nodiscard]] const NewGameConfig& config() const noexcept { return config_; }
    [[nodiscard]] SessionPhase phase() const noexcept { return phase_; }
    [[nodiscard]] eng::Color human_color() const noexcept { return human_color_; }
    [[nodiscard]] eng::Color engine_color() const noexcept { return engine_color_; }
    [[nodiscard]] eng::Color board_bottom_color() const noexcept { return human_color_; }
    [[nodiscard]] bool is_engine_to_move() const noexcept;
    [[nodiscard]] bool is_modified() const noexcept { return modified_; }
    [[nodiscard]] const std::string& document_path() const noexcept { return document_path_; }

  private:
    [[nodiscard]] SessionPhase phase_for_position() const noexcept;

    NewGameConfig config_{NewGameConfig::defaults()};
    GuiGameState game_;
    GameClock clock_{config_.time_control};
    SessionPhase phase_{SessionPhase::Idle};
    eng::Color human_color_{eng::Color::White};
    eng::Color engine_color_{eng::Color::Black};
    std::string document_path_;
    bool modified_{false};
    SearchPurpose active_search_{SearchPurpose::None};
    SearchPurpose pending_search_{SearchPurpose::None};
    std::optional<eng::Color> search_side_;
    bool analysis_paused_{true};
};

#endif // GUI_GAME_SESSION_CONTROLLER_HPP
