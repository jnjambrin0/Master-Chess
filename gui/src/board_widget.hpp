#ifndef GUI_BOARD_WIDGET_HPP
#define GUI_BOARD_WIDGET_HPP

#include "board_geometry.hpp"

#include "eng/move.hpp"
#include "eng/position.hpp"
#include "eng/types.hpp"

#include <QCache>
#include <QPixmap>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QSvgRenderer>
#include <QWidget>

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <vector>

class QMouseEvent;
class QPaintEvent;
class QResizeEvent;
class QFocusEvent;
class QKeyEvent;
class QVariantAnimation;

class BoardWidget final : public QWidget {
    Q_OBJECT

  public:
    explicit BoardWidget(QWidget* parent = nullptr);
    ~BoardWidget() override;
    BoardWidget(const BoardWidget&) = delete;
    BoardWidget& operator=(const BoardWidget&) = delete;
    BoardWidget(BoardWidget&&) = delete;
    BoardWidget& operator=(BoardWidget&&) = delete;

    void set_playable(bool enabled);
    [[nodiscard]] bool playable() const noexcept { return playable_; }
    [[nodiscard]] QPixmap piece_image(eng::Piece piece, int side) const;
    void set_position(const eng::Position& position);
    void set_orientation(eng::Color bottom_color);
    void set_active_side(eng::Color color);
    void set_selected_square(std::optional<eng::Square> square);
    void set_legal_destinations(std::span<const eng::Square> squares);
    void set_check_square(std::optional<eng::Square> square);
    void set_last_move(std::optional<eng::Move> move);
    void clear_interaction();
    void set_motion_enabled(bool enabled);
    [[nodiscard]] bool is_move_animation_running() const noexcept;

    [[nodiscard]] QSize sizeHint() const override;
    [[nodiscard]] QSize minimumSizeHint() const override;
    [[nodiscard]] std::optional<eng::Square> focused_square() const noexcept {
        return focused_square_;
    }

    [[nodiscard]] eng::Square accessible_square_at(int index) const noexcept;
    [[nodiscard]] int accessible_index_of(eng::Square square) const noexcept;
    [[nodiscard]] QString accessible_square_name(int index) const;
    [[nodiscard]] QRect accessible_square_rect(int index) const;
    [[nodiscard]] bool accessible_square_selected(int index) const noexcept;
    [[nodiscard]] bool accessible_square_focused(int index) const noexcept;
    void focus_accessible_square(int index);
    void activate_accessible_square(int index);

  signals:
    void squareSelected(int square_index);
    void squareClicked(int square_index);
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    void moveGestureCompleted(int from_square_index, int to_square_index);
    void boardGeometryChanged(QRect board_rect);
    void interactionCancelled();

  protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void changeEvent(QEvent* event) override;

  private:
    struct SquarePair {
        eng::Square from;
        eng::Square to;
    };

    void cancel_gesture();
    void load_piece_renderers();
    void draw_board(QPainter& painter, const BoardGeometry& geometry) const;
    void draw_coordinates(QPainter& painter, const BoardGeometry& geometry) const;
    [[nodiscard]] QColor square_fill_color(eng::Square square) const;
    void draw_highlights(QPainter& painter, const BoardGeometry& geometry) const;
    void draw_pieces(QPainter& painter, const BoardGeometry& geometry) const;
    void draw_keyboard_focus(QPainter& painter, const BoardGeometry& geometry) const;
    void draw_piece(QPainter& painter, eng::Piece piece, QRect square_rect,
                    qreal opacity = 1.0) const;
    // NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
    void emit_move_gesture(eng::Square from_square, eng::Square to_square);

    [[nodiscard]] std::optional<eng::Square> square_at(QPoint point) const;
    [[nodiscard]] QPixmap piece_pixmap(eng::Piece piece, QSize logical_size) const;
    [[nodiscard]] std::optional<eng::Square> active_king_square() const noexcept;
    void move_keyboard_focus(int screen_file_delta, int screen_rank_delta);
    void notify_accessible_cells_changed();

    eng::Position position_{eng::Position::startpos()};
    eng::Position previous_position_{eng::Position::startpos()};
    eng::Color bottom_color_{eng::Color::White};
    eng::Color active_side_{eng::Color::White};
    std::optional<eng::Square> selected_square_;
    std::optional<eng::Square> pressed_square_;
    std::optional<eng::Square> hover_square_;
    std::optional<eng::Square> check_square_;
    std::optional<eng::Square> focused_square_;
    std::optional<SquarePair> highlighted_move_;
    std::vector<eng::Square> legal_destinations_;
    QPoint drag_start_;
    QPoint drag_position_;
    bool focus_visible_{false};
    bool playable_{true};
    bool dropping_{false};
    bool dragging_{false};
    bool position_changed_{false};
    bool motion_enabled_{true};
    std::optional<eng::Move> animated_move_;
    qreal animation_progress_{1.0};
    QVariantAnimation* move_animation_{nullptr};
    std::array<std::unique_ptr<QSvgRenderer>, eng::Piece::count> piece_renderers_{};
    // Cost is physical pixel storage in KiB, bounded independently of screen scale.
    static constexpr qsizetype kPixmapCacheKiB = 16L * 1024L;
    mutable QCache<QString, QPixmap> pixmap_cache_{kPixmapCacheKiB};
};

#endif // GUI_BOARD_WIDGET_HPP
