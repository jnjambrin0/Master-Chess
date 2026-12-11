#include "game_session.hpp"
#include "game_session_controller.hpp"

// Explicit timing fixtures and REQUIRE-guarded optionals keep these scenarios readable.
// Assertion macros are not modelled as guards by clang-tidy.
// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers, bugprone-unchecked-optional-access,
// readability-function-cognitive-complexity)

#include <eng/uci.hpp>

#include <doctest/doctest.h>

#include <chrono>

namespace {

using namespace std::chrono_literals;

[[nodiscard]] GameClock::TimePoint at(std::chrono::milliseconds offset) {
    return GameClock::TimePoint{} + offset;
}

} // namespace

TEST_CASE("GUI clock derives remaining time from monotonic timestamps and applies increment") {
    GameClock clock{TimeControl{.enabled = true, .initial = 10s, .increment = 2s}};

    clock.start(eng::Color::White, at(0ms));
    CHECK(clock.remaining(eng::Color::White, at(3s)) == 7s);
    CHECK(clock.remaining(eng::Color::Black, at(3s)) == 10s);

    REQUIRE(clock.complete_move(at(3s)));
    CHECK(clock.remaining(eng::Color::White, at(3s)) == 9s);
    CHECK(clock.active_color() == eng::Color::Black);
    CHECK(clock.remaining(eng::Color::Black, at(7s)) == 6s);
}

TEST_CASE("GUI clock pause freezes elapsed time and timeout wins over increment") {
    GameClock clock{TimeControl{.enabled = true, .initial = 6s, .increment = 5s}};

    clock.start(eng::Color::Black, at(0ms));
    clock.pause(at(2s));
    CHECK(clock.remaining(eng::Color::Black, at(100s)) == 4s);

    clock.resume(at(100s));
    CHECK(clock.flagged_color(at(104s)) == eng::Color::Black);
    CHECK_FALSE(clock.complete_move(at(104s)));
    CHECK(clock.remaining(eng::Color::Black, at(104s)) == 0ms);
}

TEST_CASE("Untimed GUI clock never flags") {
    GameClock clock{TimeControl{}};

    clock.start(eng::Color::White, at(0ms));
    CHECK_FALSE(clock.flagged_color(at(24h)).has_value());
    CHECK(clock.complete_move(at(24h)));
}

TEST_CASE("New game configuration defaults to human white versus engine at ten minutes") {
    const NewGameConfig config = NewGameConfig::defaults();

    CHECK(config.mode == GameMode::HumanVsEngine);
    CHECK(config.human_color == HumanColorChoice::White);
    CHECK(config.time_control.enabled);
    CHECK(config.time_control.initial == 10min);
    CHECK(config.time_control.increment == 0ms);
    CHECK(config.is_valid());
}

TEST_CASE("Time control rejects negative or unusable clock values") {
    CHECK(TimeControl{}.is_valid());
    CHECK_FALSE(TimeControl{.enabled = true, .initial = 0ms, .increment = 0ms}.is_valid());
    CHECK_FALSE(TimeControl{.enabled = true, .initial = 1min, .increment = -1ms}.is_valid());
}

TEST_CASE("GUI clock repeated start and resume never forgive elapsed time") {
    GameClock clock{TimeControl{.enabled = true, .initial = 10s, .increment = 0ms}};
    clock.start(eng::Color::White, at(0ms));
    clock.start(eng::Color::White, at(2s));
    clock.resume(at(4s));
    CHECK(clock.remaining(eng::Color::White, at(6s)) == 4s);
}

TEST_CASE("GUI session rejects a move at flag fall without changing the position") {
    GameSessionController session;
    session.start_new_game({.mode = GameMode::HumanVsHuman,
                            .time_control = {.enabled = true, .initial = 1s, .increment = 2s}});
    session.begin_turn(at(0ms));
    const auto initial = session.game().position().to_fen();
    const auto move = eng::move_from_uci(session.game().position(), "e2e4");
    REQUIRE(move.has_value());
    CHECK(session.try_move(move->from(), move->to(), at(1s)).kind ==
          GuiGameState::MoveAttemptKind::GameOver);
    CHECK(session.game().position().to_fen() == initial);
    CHECK(session.game().move_count() == 0U);
    CHECK(session.game().status().kind == GuiGameState::StatusKind::Timeout);
    CHECK(session.game().status().winner == eng::Color::Black);
    CHECK(session.is_modified());
}

TEST_CASE("GUI session resolves human black and advances a timed engine turn") {
    GameSessionController session;
    const NewGameConfig config{
        .mode = GameMode::HumanVsEngine,
        .human_color = HumanColorChoice::Black,
        .time_control = TimeControl{.enabled = true, .initial = 10min, .increment = 0ms},
    };

    session.start_new_game(config);
    CHECK(session.human_color() == eng::Color::Black);
    CHECK(session.engine_color() == eng::Color::White);
    CHECK(session.board_bottom_color() == eng::Color::Black);
    CHECK(session.phase() == SessionPhase::EngineStarting);
    CHECK_FALSE(session.is_modified());

    const auto initial_pgn = session.game().to_pgn_game();
    CHECK(gui::pgn::header_value(initial_pgn.headers, "TimeControl") == "600+0");
    CHECK(gui::pgn::header_value(initial_pgn.headers, "White") == "LocalChessEngine");
    CHECK(gui::pgn::header_value(initial_pgn.headers, "Black") == "Human");

    session.begin_turn(at(0ms));
    CHECK(session.phase() == SessionPhase::EngineThinking);
    CHECK(session.clock().active_color() == eng::Color::White);
    const auto move = eng::move_from_uci(session.game().position(), "e2e4");
    REQUIRE(move.has_value());
    REQUIRE(session.game().try_move(move->from(), move->to()).kind ==
            GuiGameState::MoveAttemptKind::Applied);
    REQUIRE(session.move_applied(at(2s)));
    CHECK(session.phase() == SessionPhase::HumanTurn);
    CHECK(session.clock().remaining(eng::Color::White, at(2s)) == 598s);
    CHECK(session.is_modified());

    session.mark_saved("game.pgn");
    CHECK_FALSE(session.is_modified());
    CHECK(session.document_path() == "game.pgn");
}

TEST_CASE("GUI session loads FEN as modified untimed human game") {
    GameSessionController session;
    const auto position = eng::Position::from_fen("4k3/8/8/8/8/8/8/R3K3 b - - 0 1");
    REQUIRE(position.has_value());

    session.load_position(*position);
    CHECK(session.game().position().to_fen() == position->to_fen());
    CHECK(session.config().mode == GameMode::HumanVsHuman);
    CHECK_FALSE(session.config().time_control.enabled);
    CHECK(session.phase() == SessionPhase::HumanTurn);
    CHECK(session.is_modified());
}

TEST_CASE("GUI session loads PGN as an unmodified document") {
    GameSessionController session;
    const auto pgn = gui::pgn::parse_game("1. e4 *");
    REQUIRE(pgn.has_value());

    REQUIRE(session.load_pgn(*pgn, "loaded.pgn"));
    CHECK(session.game().move_count() == 1U);
    CHECK(session.document_path() == "loaded.pgn");
    CHECK_FALSE(session.is_modified());
    CHECK(session.config().mode == GameMode::HumanVsHuman);
    CHECK_FALSE(session.config().time_control.enabled);
}

TEST_CASE("GUI session gives engine moves priority and discards stopped analysis results") {
    GameSessionController session;
    session.begin_search(SearchPurpose::Analysis, eng::Color::White);
    session.queue_search(SearchPurpose::Analysis);
    session.queue_search(SearchPurpose::EngineMove);
    session.queue_search(SearchPurpose::Analysis);
    CHECK(session.pending_search() == SearchPurpose::EngineMove);
    session.cancel_search();
    CHECK(session.consume_search_result() == SearchPurpose::None);
    CHECK(session.pending_search() == SearchPurpose::EngineMove);
    CHECK(session.game().move_count() == 0U);
    session.begin_search(SearchPurpose::EngineMove, eng::Color::Black);
    CHECK(session.pending_search() == SearchPurpose::None);
    CHECK(session.search_side() == eng::Color::Black);
    CHECK(session.consume_search_result() == SearchPurpose::EngineMove);
    CHECK(session.consume_search_result() == SearchPurpose::None);
}

TEST_CASE("GUI session history navigation pauses clocks without changing mode or document") {
    GameSessionController session;
    session.start_new_game({.mode = GameMode::HumanVsHuman,
                            .time_control = {.enabled = true, .initial = 10s, .increment = 0ms}});
    session.begin_turn(at(0ms));
    const auto move = eng::move_from_uci(session.game().position(), "e2e4");
    REQUIRE(move.has_value());
    REQUIRE(session.try_move(move->from(), move->to(), at(1s)).kind ==
            GuiGameState::MoveAttemptKind::Applied);
    session.mark_saved("clock.pgn");
    REQUIRE(session.navigate_to_ply(0U, at(3s)));
    CHECK_FALSE(session.clock().is_running());
    CHECK(session.clock().remaining(eng::Color::Black, at(100s)) == 8s);
    REQUIRE(session.navigate_to_ply(1U, at(100s)));
    CHECK(session.clock().remaining(eng::Color::Black, at(102s)) == 6s);
    CHECK(session.config().time_control.enabled);
    CHECK_FALSE(session.is_modified());
}

TEST_CASE("GUI history cannot overwrite a result and analysis is opt-in per document") {
    GameSessionController session;
    CHECK(session.analysis_paused());
    session.set_analysis_paused(false);
    const auto parsed = gui::pgn::parse_game("1. e4 e5 1-0");
    REQUIRE(parsed.has_value());
    REQUIRE(session.load_pgn(*parsed, "history.pgn"));
    CHECK(session.analysis_paused());
    REQUIRE(session.navigate_to_ply(1, at(1s)));
    CHECK_FALSE(session.resign(eng::Color::White, at(2s)));
    CHECK_FALSE(session.is_modified());
    CHECK(session.game().to_pgn_game().result == "1-0");
    session.set_analysis_paused(false);
    session.load_position(eng::Position::startpos());
    CHECK(session.analysis_paused());
}

TEST_CASE("GUI protects annotated PGN originals even with no variations") {
    for (const auto* text : {"1. e4 {note} *", "1. e4 $1 *", "1. e4! *", "1. e4 ; note\n*"}) {
        auto parsed = gui::pgn::parse_game(text);
        REQUIRE(parsed.has_value());
        CHECK_FALSE(parsed->warnings.empty());
    }
}

TEST_CASE("GUI declared results survive history navigation and PGN round trip") {
    for (const bool timeout : {false, true}) {
        GuiGameState game;
        const auto move = eng::move_from_uci(game.position(), "e2e4");
        REQUIRE(move.has_value());
        REQUIRE(game.try_move(move->from(), move->to()).kind ==
                GuiGameState::MoveAttemptKind::Applied);
        REQUIRE(
            (timeout ? game.declare_timeout(eng::Color::Black) : game.resign(eng::Color::Black)));
        REQUIRE(game.go_to_ply(0U));
        CHECK_FALSE(game.status().terminal);
        REQUIRE(game.go_to_ply(1U));
        CHECK(game.status().terminal);
        CHECK(game.status().winner == eng::Color::White);
        GuiGameState loaded;
        REQUIRE(loaded.load_pgn_game(game.to_pgn_game()));
        CHECK(loaded.status().kind == game.status().kind);
        CHECK(loaded.status().winner == eng::Color::White);
        CHECK(loaded.to_pgn_game().result == "1-0");
    }
}
TEST_CASE("GUI timeout and resignation do not award a win to impossible mating material") {
    struct Fixture {
        const char* fen;
        bool black_can_mate;
    };
    for (const auto fixture : {
             Fixture{"4k3/8/8/8/8/8/8/R3K3 w - - 0 1", false},
             Fixture{"4k3/8/8/8/8/8/8/r3K3 w - - 0 1", true},
             Fixture{"4k3/8/8/8/8/8/8/Q1b1K3 w - - 0 1", false},
             Fixture{"4k3/8/8/8/8/8/8/Qn2K3 w - - 0 1", false},
             Fixture{"4k3/8/8/8/8/8/8/Rn2K3 w - - 0 1", true},
             Fixture{"4k3/8/8/8/8/8/P7/2b1K3 w - - 0 1", true},
         }) {
        for (const bool timeout : {true, false}) {
            GuiGameState game;
            const auto position = eng::Position::from_fen(fixture.fen);
            REQUIRE(position.has_value());
            game.set_position(*position);
            REQUIRE_FALSE(game.status().terminal);
            REQUIRE((timeout ? game.declare_timeout(eng::Color::White)
                             : game.resign(eng::Color::White)));
            CHECK(game.status().winner ==
                  (fixture.black_can_mate ? eng::Color::Black : eng::Color::None));
            CHECK(game.to_pgn_game().result == (fixture.black_can_mate ? "0-1" : "1/2-1/2"));
            GuiGameState round_trip;
            REQUIRE(round_trip.load_pgn_game(game.to_pgn_game()));
            CHECK(round_trip.status().winner == game.status().winner);
        }
    }
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers, bugprone-unchecked-optional-access,
// readability-function-cognitive-complexity)
