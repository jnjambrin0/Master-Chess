#include "game_session_controller.hpp"

#include <utility>

GameSessionController::GameSessionController() { start_new_game(NewGameConfig::defaults()); }

void GameSessionController::queue_search(SearchPurpose purpose) {
    if (purpose == SearchPurpose::None || game_.status().terminal ||
        (purpose == SearchPurpose::Analysis && analysis_paused_)) {
        return;
    }
    if (purpose == SearchPurpose::EngineMove || pending_search_ != SearchPurpose::EngineMove) {
        pending_search_ = purpose;
    }
}

void GameSessionController::clear_queued_search(SearchPurpose purpose) {
    if (pending_search_ == purpose) {
        pending_search_ = SearchPurpose::None;
    }
}

void GameSessionController::begin_search(SearchPurpose purpose, eng::Color side) {
    active_search_ = purpose;
    search_side_ = side;
    clear_queued_search(purpose);
    phase_ = purpose == SearchPurpose::EngineMove ? SessionPhase::EngineThinking
                                                  : SessionPhase::Analyzing;
}

void GameSessionController::cancel_search() {
    active_search_ = SearchPurpose::None;
    search_side_.reset();
    phase_ = game_.is_at_latest_ply() ? phase_for_position() : SessionPhase::Idle;
}

SearchPurpose GameSessionController::consume_search_result() {
    const auto purpose = active_search_;
    if (purpose != SearchPurpose::None) {
        cancel_search();
    }
    return purpose;
}

void GameSessionController::start_new_game(const NewGameConfig& config,
                                           eng::Color resolved_random_color) {
    config_ = config.is_valid() ? config : NewGameConfig::defaults();
    if (config_.human_color == HumanColorChoice::Random) {
        human_color_ =
            eng::is_valid_color(resolved_random_color) ? resolved_random_color : eng::Color::White;
    } else {
        human_color_ =
            config_.human_color == HumanColorChoice::Black ? eng::Color::Black : eng::Color::White;
    }
    engine_color_ =
        config_.mode == GameMode::HumanVsEngine ? eng::opposite(human_color_) : eng::Color::None;
    analysis_paused_ = true;
    active_search_ = SearchPurpose::None;
    pending_search_ = SearchPurpose::None;
    search_side_.reset();
    game_.new_game();
    if (config_.time_control.enabled) {
        const auto initial_seconds =
            std::chrono::duration_cast<std::chrono::seconds>(config_.time_control.initial).count();
        const auto increment_seconds =
            std::chrono::duration_cast<std::chrono::seconds>(config_.time_control.increment)
                .count();
        game_.set_pgn_header("TimeControl", std::to_string(initial_seconds) + "+" +
                                                std::to_string(increment_seconds));
    }
    if (config_.mode == GameMode::HumanVsEngine) {
        game_.set_pgn_header("White",
                             human_color_ == eng::Color::White ? "Human" : "LocalChessEngine");
        game_.set_pgn_header("Black",
                             human_color_ == eng::Color::Black ? "Human" : "LocalChessEngine");
    }
    clock_.reset(config_.time_control);
    document_path_.clear();
    modified_ = false;
    phase_ = phase_for_position();
}

void GameSessionController::load_position(const eng::Position& position) {
    config_ = NewGameConfig{.mode = GameMode::HumanVsHuman,
                            .human_color = HumanColorChoice::White,
                            .time_control = TimeControl{}};
    human_color_ = eng::Color::White;
    engine_color_ = eng::Color::None;
    game_.set_position(position);
    analysis_paused_ = true;
    active_search_ = SearchPurpose::None;
    pending_search_ = SearchPurpose::None;
    search_side_.reset();
    clock_.reset(config_.time_control);
    document_path_.clear();
    modified_ = true;
    phase_ = phase_for_position();
}

bool GameSessionController::load_pgn(const gui::pgn::Game& game, std::string path) {
    if (!game_.load_pgn_game(game)) {
        return false;
    }
    analysis_paused_ = true;
    active_search_ = SearchPurpose::None;
    pending_search_ = SearchPurpose::None;
    search_side_.reset();
    config_ = NewGameConfig{.mode = GameMode::HumanVsHuman,
                            .human_color = HumanColorChoice::White,
                            .time_control = TimeControl{}};
    human_color_ = eng::Color::White;
    engine_color_ = eng::Color::None;
    clock_.reset(config_.time_control);
    document_path_ = std::move(path);
    modified_ = false;
    phase_ = phase_for_position();
    return true;
}

void GameSessionController::begin_turn(GameClock::TimePoint now) {
    if (game_.status().terminal) {
        phase_ = SessionPhase::Terminal;
        return;
    }
    clock_.start(game_.position().side_to_move(), now);
    phase_ = is_engine_to_move() ? SessionPhase::EngineThinking : SessionPhase::HumanTurn;
}

// Coordinates are an ordered from/to pair, matching GuiGameState and UCI.
// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
GuiGameState::MoveAttempt GameSessionController::try_move(eng::Square from_square,
                                                          eng::Square to_square,
                                                          GameClock::TimePoint now,
                                                          std::optional<eng::PieceType> promotion) {
    if (const auto flagged = clock_.flagged_color(now); flagged.has_value()) {
        (void)declare_timeout(*flagged, now);
        return {.kind = GuiGameState::MoveAttemptKind::GameOver};
    }
    auto attempt = game_.try_move(from_square, to_square, promotion);
    if (attempt.kind == GuiGameState::MoveAttemptKind::Applied) {
        (void)move_applied(now);
    }
    return attempt;
}

bool GameSessionController::move_applied(GameClock::TimePoint now) {
    const eng::Color moving_color = clock_.active_color();
    if (!clock_.complete_move(now)) {
        (void)game_.declare_timeout(moving_color);
        modified_ = true;
        phase_ = SessionPhase::Terminal;
        return false;
    }
    modified_ = true;
    phase_ = phase_for_position();
    if (game_.status().terminal) {
        clock_.pause(now);
    }
    return true;
}

void GameSessionController::pause_clock(GameClock::TimePoint now) { clock_.pause(now); }

bool GameSessionController::navigate_to_ply(std::size_t ply, GameClock::TimePoint now) {
    if (ply > game_.move_count()) {
        return false;
    }
    if (const auto flagged = clock_.flagged_color(now); flagged.has_value()) {
        (void)declare_timeout(*flagged, now);
    }
    clock_.pause(now);
    if (!game_.go_to_ply(ply)) {
        return false;
    }
    phase_ = game_.is_at_latest_ply() ? phase_for_position() : SessionPhase::Idle;
    if (game_.is_at_latest_ply() && !game_.status().terminal && !is_engine_to_move()) {
        begin_turn(now);
    }
    return true;
}

bool GameSessionController::resign(eng::Color color, GameClock::TimePoint now) {
    if (!game_.is_at_latest_ply() || !game_.resign(color)) {
        return false;
    }
    clock_.pause(now);
    modified_ = true;
    phase_ = SessionPhase::Terminal;
    analysis_paused_ = true;
    active_search_ = SearchPurpose::None;
    pending_search_ = SearchPurpose::None;
    search_side_.reset();
    return true;
}

bool GameSessionController::declare_timeout(eng::Color color, GameClock::TimePoint now) {
    if (!game_.declare_timeout(color)) {
        return false;
    }
    clock_.pause(now);
    modified_ = true;
    phase_ = SessionPhase::Terminal;
    analysis_paused_ = true;
    active_search_ = SearchPurpose::None;
    pending_search_ = SearchPurpose::None;
    search_side_.reset();
    return true;
}

void GameSessionController::mark_saved(std::string path) {
    document_path_ = std::move(path);
    modified_ = false;
}

bool GameSessionController::is_engine_to_move() const noexcept {
    return eng::is_valid_color(engine_color_) && game_.position().side_to_move() == engine_color_;
}

SessionPhase GameSessionController::phase_for_position() const noexcept {
    if (game_.status().terminal) {
        return SessionPhase::Terminal;
    }
    return is_engine_to_move() ? SessionPhase::EngineStarting : SessionPhase::HumanTurn;
}
