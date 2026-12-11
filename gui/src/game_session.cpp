#include "game_session.hpp"

#include <algorithm>

namespace {
constexpr auto kMaximumClock = std::chrono::hours{24};
} // namespace

bool TimeControl::is_valid() const noexcept {
    if (initial.count() < 0 || increment.count() < 0 || initial > kMaximumClock ||
        increment > std::chrono::hours{1}) {
        return false;
    }
    return !enabled || initial.count() > 0;
}

NewGameConfig NewGameConfig::defaults() noexcept { return {}; }

bool NewGameConfig::is_valid() const noexcept {
    return (mode == GameMode::HumanVsHuman || mode == GameMode::HumanVsEngine) &&
           (human_color == HumanColorChoice::White || human_color == HumanColorChoice::Black ||
            human_color == HumanColorChoice::Random) &&
           time_control.is_valid();
}

GameClock::GameClock(TimeControl control) { reset(control); }

void GameClock::reset(TimeControl control) {
    control_ = control.is_valid() ? control : TimeControl{};
    remaining_.fill(control_.initial);
    active_color_ = eng::Color::None;
    started_at_ = {};
    flagged_color_.reset();
    running_ = false;
}

void GameClock::start(eng::Color color, TimePoint now) {
    if (!eng::is_valid_color(color)) {
        return;
    }
    if (running_) {
        apply_elapsed(now);
    }
    active_color_ = color;
    started_at_ = now;
    running_ = control_.enabled && !flagged_color_.has_value();
}

void GameClock::pause(TimePoint now) {
    if (!running_) {
        return;
    }
    apply_elapsed(now);
    running_ = false;
}

void GameClock::resume(TimePoint now) {
    if (running_) {
        return;
    }
    if (!control_.enabled || !eng::is_valid_color(active_color_) || flagged_color_.has_value()) {
        return;
    }
    started_at_ = now;
    running_ = true;
}

bool GameClock::complete_move(TimePoint now) {
    if (!eng::is_valid_color(active_color_)) {
        return false;
    }

    if (!control_.enabled) {
        active_color_ = eng::opposite(active_color_);
        started_at_ = now;
        return true;
    }

    if (running_) {
        apply_elapsed(now);
    }
    const std::size_t index = color_index(active_color_);
    if (flagged_color_.has_value() || remaining_[index].count() <= 0) {
        remaining_[index] = Duration{0};
        flagged_color_ = active_color_;
        running_ = false;
        return false;
    }

    remaining_[index] += control_.increment;
    active_color_ = eng::opposite(active_color_);
    started_at_ = now;
    running_ = true;
    return true;
}

GameClock::Duration GameClock::remaining(eng::Color color, TimePoint now) const noexcept {
    if (!eng::is_valid_color(color)) {
        return Duration{0};
    }

    Duration value = remaining_[color_index(color)];
    if (control_.enabled && running_ && color == active_color_) {
        const Duration elapsed =
            std::max(Duration{0}, std::chrono::duration_cast<Duration>(now - started_at_));
        value -= elapsed;
    }
    return std::max(Duration{0}, value);
}

std::optional<eng::Color> GameClock::flagged_color(TimePoint now) const noexcept {
    if (flagged_color_.has_value()) {
        return flagged_color_;
    }
    if (control_.enabled && running_ && remaining(active_color_, now).count() <= 0) {
        return active_color_;
    }
    return std::nullopt;
}

std::size_t GameClock::color_index(eng::Color color) noexcept {
    return color == eng::Color::Black ? 1U : 0U;
}

void GameClock::apply_elapsed(TimePoint now) {
    if (!control_.enabled || !running_ || !eng::is_valid_color(active_color_)) {
        return;
    }

    const Duration elapsed =
        std::max(Duration{0}, std::chrono::duration_cast<Duration>(now - started_at_));
    const std::size_t index = color_index(active_color_);
    remaining_[index] = std::max(Duration{0}, remaining_[index] - elapsed);
    started_at_ = now;
    if (remaining_[index].count() <= 0) {
        flagged_color_ = active_color_;
    }
}
