#ifndef GUI_BOARD_GEOMETRY_HPP
#define GUI_BOARD_GEOMETRY_HPP

#include <eng/types.hpp>

#include <QPoint>
#include <QRect>

#include <optional>

class BoardGeometry final {
  public:
    explicit BoardGeometry(QRect bounds = {}, eng::Color bottom_color = eng::Color::White);

    [[nodiscard]] QRect bounds() const noexcept { return bounds_; }
    [[nodiscard]] QRect board_rect() const noexcept;
    [[nodiscard]] int square_size() const noexcept;
    [[nodiscard]] QRect square_rect(eng::Square square) const noexcept;
    [[nodiscard]] std::optional<eng::Square> square_at(QPoint point) const noexcept;

  private:
    QRect bounds_;
    eng::Color bottom_color_{eng::Color::White};
};

#endif // GUI_BOARD_GEOMETRY_HPP
