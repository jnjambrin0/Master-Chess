#ifndef GUI_GAME_SESSION_HPP
#define GUI_GAME_SESSION_HPP

#include <eng/types.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <optional>

enum class GameMode : std::uint8_t { HumanVsHuman, HumanVsEngine };
enum class HumanColorChoice : std::uint8_t { White, Black, Random };
enum class SessionPhase : std::uint8_t {
    Idle,
    HumanTurn,
    EngineStarting,
    EngineThinking,
    Analyzing,
    Stopping,
    Terminal
};

struct TimeControl final {
    bool enabled{false};
    std::chrono::milliseconds initial{0};
    std::chrono::milliseconds increment{0};

    friend bool operator==(const TimeControl& lhs, const TimeControl& rhs) = default;

    [[nodiscard]] bool is_valid() const noexcept;
};

struct NewGameConfig final {
    static constexpr auto kDefaultInitialTime = std::chrono::minutes{10};
    GameMode mode{GameMode::HumanVsEngine};
    HumanColorChoice human_color{HumanColorChoice::White};
    TimeControl time_control{
        .enabled = true, .initial = kDefaultInitialTime, .increment = std::chrono::milliseconds{0}};

    friend bool operator==(const NewGameConfig& lhs, const NewGameConfig& rhs) = default;

    [[nodiscard]] static NewGameConfig defaults() noexcept;
    [[nodiscard]] bool is_valid() const noexcept;
};

class GameClock final {
  public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;
    using Duration = std::chrono::milliseconds;

    explicit GameClock(TimeControl control = {});

    void reset(TimeControl control);
    void start(eng::Color color, TimePoint now);
    void pause(TimePoint now);
    void resume(TimePoint now);
    [[nodiscard]] bool complete_move(TimePoint now);

    [[nodiscard]] TimeControl time_control() const noexcept { return control_; }
    [[nodiscard]] eng::Color active_color() const noexcept { return active_color_; }
    [[nodiscard]] bool is_running() const noexcept { return running_; }
    [[nodiscard]] Duration remaining(eng::Color color, TimePoint now) const noexcept;
    [[nodiscard]] std::optional<eng::Color> flagged_color(TimePoint now) const noexcept;

  private:
    [[nodiscard]] static std::size_t color_index(eng::Color color) noexcept;
    void apply_elapsed(TimePoint now);

    TimeControl control_;
    std::array<Duration, 2> remaining_{};
    eng::Color active_color_{eng::Color::None};
    TimePoint started_at_;
    std::optional<eng::Color> flagged_color_;
    bool running_{false};
};

#endif // GUI_GAME_SESSION_HPP
