#include "board_geometry.hpp"

#include <algorithm>

namespace {

constexpr int kBoardDimension = 8;

} // namespace

BoardGeometry::BoardGeometry(QRect bounds, eng::Color bottom_color)
    : bounds_{bounds},
      bottom_color_{eng::is_valid_color(bottom_color) ? bottom_color : eng::Color::White} {}

QRect BoardGeometry::board_rect() const noexcept {
    const int usable_side = std::min(bounds_.width(), bounds_.height());
    const int cell_size = usable_side / kBoardDimension;
    if (cell_size <= 0) {
        return {};
    }

    const int side = cell_size * kBoardDimension;
    return QRect{bounds_.left() + ((bounds_.width() - side) / 2),
                 bounds_.top() + ((bounds_.height() - side) / 2), side, side};
}

int BoardGeometry::square_size() const noexcept {
    const QRect board = board_rect();
    return board.isEmpty() ? 0 : board.width() / kBoardDimension;
}

QRect BoardGeometry::square_rect(eng::Square square) const noexcept {
    const QRect board = board_rect();
    const int cell_size = square_size();
    if (!square.is_valid() || board.isEmpty() || cell_size <= 0) {
        return {};
    }

    const int file = square.file().index();
    const int rank = square.rank().index();
    const int column = bottom_color_ == eng::Color::White ? file : (kBoardDimension - 1 - file);
    const int row = bottom_color_ == eng::Color::White ? (kBoardDimension - 1 - rank) : rank;
    return QRect{board.left() + (column * cell_size), board.top() + (row * cell_size), cell_size,
                 cell_size};
}

std::optional<eng::Square> BoardGeometry::square_at(QPoint point) const noexcept {
    const QRect board = board_rect();
    const int cell_size = square_size();
    if (board.isEmpty() || cell_size <= 0 || !board.contains(point)) {
        return std::nullopt;
    }

    const int column = (point.x() - board.left()) / cell_size;
    const int row = (point.y() - board.top()) / cell_size;
    if (column < 0 || column >= kBoardDimension || row < 0 || row >= kBoardDimension) {
        return std::nullopt;
    }

    const int file = bottom_color_ == eng::Color::White ? column : (kBoardDimension - 1 - column);
    const int rank = bottom_color_ == eng::Color::White ? (kBoardDimension - 1 - row) : row;
    return eng::Square::from_file_rank(eng::File::from_index(file), eng::Rank::from_index(rank));
}
