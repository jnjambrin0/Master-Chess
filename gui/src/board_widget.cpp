#include "board_widget.hpp"

#include <QAccessibilityHints>
#include <QAccessible>
#include <QApplication>
#include <QColor>
#include <QFocusEvent>
#include <QFont>
#include <QFontMetrics>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QResizeEvent>
#include <QScopedValueRollback>
#include <QSizePolicy>
#include <QStringList>
#include <QStyle>
#include <QStyleHints>
#include <QSvgRenderer>
#include <QVariantAnimation>

#include <algorithm>
#include <cmath>
#include <utility>

namespace {

constexpr int kBoardFiles = 8;
constexpr int kBoardRanks = 8;
constexpr int kPreferredBoardSize = 640;
constexpr int kMinimumBoardSize = 320;
constexpr int kLegalQuietHintMinimumDiameter = 8;
constexpr int kLegalQuietHintDivisor = 5;
constexpr int kLegalCaptureHintMinimumInset = 4;
constexpr int kLegalCaptureHintInsetDivisor = 12;
constexpr int kMinimumCaptureHintPenWidth = 3;
constexpr int kCaptureHintPenDivisor = 18;
constexpr qreal kPieceInsetRatio = 0.045;
constexpr qreal kDragPieceOpacity = 0.82;
constexpr int kCoordinateFontDivisor = 7;
constexpr int kCoordinateMinimumPixelSize = 9;
constexpr int kCoordinateInset = 3;
constexpr int kCompactCellLimit = 56;
constexpr int kCompactFileInset = 1;
constexpr int kMoveDurationMs = 145;
constexpr int kDarkPaletteThreshold = 128;
constexpr int kSelectionAlpha = 80;
constexpr int kLastMoveCornerDivisor = 5;
// sRGB transfer function and WCAG relative-luminance coefficients.
constexpr qreal kSrgbLinearThreshold = 0.04045;
constexpr qreal kSrgbLinearScale = 12.92;
constexpr qreal kSrgbOffset = 0.055;
constexpr qreal kSrgbScale = 1.055;
constexpr qreal kSrgbExponent = 2.4;
constexpr qreal kRedLuminance = 0.2126;
constexpr qreal kGreenLuminance = 0.7152;
constexpr qreal kBlueLuminance = 0.0722;
constexpr qreal kInkThreshold = 0.179;

constexpr std::array<const char*, eng::Piece::count> kPieceResourcePaths{
    ":/pieces/white_pawn.svg", ":/pieces/white_knight.svg", ":/pieces/white_bishop.svg",
    ":/pieces/white_rook.svg", ":/pieces/white_queen.svg",  ":/pieces/white_king.svg",
    ":/pieces/black_pawn.svg", ":/pieces/black_knight.svg", ":/pieces/black_bishop.svg",
    ":/pieces/black_rook.svg", ":/pieces/black_queen.svg",  ":/pieces/black_king.svg",
};

[[nodiscard]] bool high_contrast() {
    return QGuiApplication::styleHints()->accessibility()->contrastPreference() ==
           Qt::ContrastPreference::HighContrast;
}
[[nodiscard]] QColor light_square_color(const QPalette& palette) {
    if (high_contrast()) {
        return QColor{0xfff7df};
    }
    return palette.window().color().lightness() < kDarkPaletteThreshold ? QColor{0xc6c6b5}
                                                                        : QColor{0xf1e9d8};
}
[[nodiscard]] QColor dark_square_color(const QPalette& palette) {
    if (high_contrast()) {
        return QColor{0x354f48};
    }
    return palette.window().color().lightness() < kDarkPaletteThreshold ? QColor{0x486658}
                                                                        : QColor{0x59816e};
}
[[nodiscard]] QColor contrast_ink(const QColor& background) {
    const auto linear = [](qreal value) {
        return value <= kSrgbLinearThreshold
                   ? value / kSrgbLinearScale
                   : std::pow((value + kSrgbOffset) / kSrgbScale, kSrgbExponent);
    };
    const qreal luminance = (kRedLuminance * linear(background.redF())) +
                            (kGreenLuminance * linear(background.greenF())) +
                            (kBlueLuminance * linear(background.blueF()));
    return luminance > kInkThreshold ? QColor{Qt::black} : QColor{Qt::white};
}
[[nodiscard]] QColor board_border_color() { return QColor{QStringLiteral("#262d2a")}; }
[[nodiscard]] QColor last_move_color() { return QColor{QStringLiteral("#87edca62")}; }
[[nodiscard]] QColor selected_square_color(const QPalette& palette) {
    QColor accent = palette.highlight().color();
    accent.setAlpha(kSelectionAlpha);
    return accent;
}
[[nodiscard]] QColor hover_square_color() { return QColor{QStringLiteral("#3effffff")}; }
[[nodiscard]] QColor check_square_color() { return QColor{QStringLiteral("#b2e35e4e")}; }

[[nodiscard]] QColor composite_color(const QColor& background, const QColor& overlay) {
    const float alpha = overlay.alphaF();
    const float remaining = 1.0F - alpha;
    return QColor::fromRgbF((background.redF() * remaining) + (overlay.redF() * alpha),
                            (background.greenF() * remaining) + (overlay.greenF() * alpha),
                            (background.blueF() * remaining) + (overlay.blueF() * alpha));
}

[[nodiscard]] int device_ratio_key(qreal ratio) {
    return static_cast<int>(std::lround(ratio * 100.0));
}

[[nodiscard]] bool is_left_button(QMouseEvent* event) {
    return event != nullptr && event->button() == Qt::LeftButton;
}

[[nodiscard]] QString square_name(eng::Square square) {
    if (!square.is_valid()) {
        return {};
    }
    return QStringLiteral("%1%2")
        .arg(QChar{static_cast<char16_t>('a' + square.file().index())})
        .arg(square.rank().index() + 1);
}

[[nodiscard]] QString piece_name(eng::Piece piece) {
    if (piece.is_none()) {
        return BoardWidget::tr("empty");
    }
    QString type;
    switch (piece.type()) {
    case eng::PieceType::Pawn:
        type = BoardWidget::tr("pawn");
        break;
    case eng::PieceType::Knight:
        type = BoardWidget::tr("knight");
        break;
    case eng::PieceType::Bishop:
        type = BoardWidget::tr("bishop");
        break;
    case eng::PieceType::Rook:
        type = BoardWidget::tr("rook");
        break;
    case eng::PieceType::Queen:
        type = BoardWidget::tr("queen");
        break;
    case eng::PieceType::King:
        type = BoardWidget::tr("king");
        break;
    case eng::PieceType::None:
        return BoardWidget::tr("empty");
    }
    return (piece.color() == eng::Color::White ? BoardWidget::tr("white %1")
                                               : BoardWidget::tr("black %1"))
        .arg(type);
}

} // namespace

BoardWidget::BoardWidget(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("boardWidget"));
    setAccessibleName(tr("Chess board"));
    setFocusPolicy(Qt::StrongFocus);
    connect(QGuiApplication::styleHints()->accessibility(),
            &QAccessibilityHints::contrastPreferenceChanged, this, [this]() { update(); });
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    load_piece_renderers();
    // Created after renderer setup; QObject parents own animation lifetime.
    move_animation_ = new QVariantAnimation(this); // NOLINT(cppcoreguidelines-owning-memory,
                                                   // cppcoreguidelines-prefer-member-initializer)
    move_animation_->setStartValue(0.0);
    move_animation_->setEndValue(1.0);
    move_animation_->setEasingCurve(QEasingCurve::OutCubic);
    connect(move_animation_, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        animation_progress_ = value.toReal();
        update();
    });
    connect(move_animation_, &QVariantAnimation::finished, this, [this]() {
        animation_progress_ = 1.0;
        animated_move_.reset();
        update();
    });
}

BoardWidget::~BoardWidget() = default;

void BoardWidget::set_playable(bool enabled) {
    if (playable_ == enabled) {
        return;
    }
    playable_ = enabled;
    if (!enabled) {
        cancel_gesture();
    }
    notify_accessible_cells_changed();
}

void BoardWidget::cancel_gesture() {
    const bool active = pressed_square_.has_value() || selected_square_.has_value();
    pressed_square_.reset();
    hover_square_.reset();
    dragging_ = false;
    unsetCursor();
    if (active && playable_) {
        selected_square_.reset();
        legal_destinations_.clear();
        emit interactionCancelled();
        update();
    }
}

void BoardWidget::focusOutEvent(QFocusEvent* event) {
    if (pressed_square_) {
        cancel_gesture();
    }
    QWidget::focusOutEvent(event);
    update();
}

QPixmap BoardWidget::piece_image(eng::Piece piece, int side) const {
    return piece_pixmap(piece, QSize{side, side});
}

void BoardWidget::set_position(const eng::Position& position) {
    if (position.to_fen() == position_.to_fen()) {
        return;
    }
    if (move_animation_ != nullptr) {
        move_animation_->stop();
    }
    animated_move_.reset();
    position_changed_ = position.zobrist_key() != position_.zobrist_key();
    if (position_changed_) {
        previous_position_ = position_;
    }
    position_ = position;
    clear_interaction();
    notify_accessible_cells_changed();
    update();
}

void BoardWidget::set_orientation(eng::Color bottom_color) {
    if (!eng::is_valid_color(bottom_color) || bottom_color_ == bottom_color) {
        return;
    }

    cancel_gesture();
    bottom_color_ = bottom_color;
    notify_accessible_cells_changed();
    update();
}

void BoardWidget::set_active_side(eng::Color color) {
    if (!eng::is_valid_color(color)) {
        return;
    }

    if (active_side_ != color || !focused_square_.has_value()) {
        active_side_ = color;
        focused_square_ = active_king_square();
    }
    setAccessibleDescription(color == eng::Color::White ? tr("White to move")
                                                        : tr("Black to move"));
    update();
}

void BoardWidget::notify_accessible_cells_changed() {
    if (!QAccessible::isActive() || !isVisible()) {
        return;
    }
    // The 8x8 structure and cell identities never change. Cocoa rebuilds its
    // virtual rows on TableModelChanged. Qt 6.10.3 also deletes a table's
    // interface when a cell notification replaces an unqueried Cocoa cell
    // placeholder. Notify the table; names/rectangles are read live from each
    // stable cell when assistive technology traverses it.
    QAccessibleEvent changed{this, QAccessible::NameChanged};
    QAccessible::updateAccessibility(&changed);
}

void BoardWidget::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        setAccessibleName(tr("Chess board"));
        set_active_side(active_side_);
        notify_accessible_cells_changed();
    }
}

void BoardWidget::set_selected_square(std::optional<eng::Square> square) {
    if (square.has_value() && !square->is_valid()) {
        square.reset();
    }

    selected_square_ = square;
    update();
}

void BoardWidget::set_legal_destinations(std::span<const eng::Square> squares) {
    legal_destinations_.clear();
    legal_destinations_.reserve(squares.size());
    for (const auto square : squares) {
        if (square.is_valid() &&
            std::ranges::find(legal_destinations_, square) == legal_destinations_.end()) {
            legal_destinations_.push_back(square);
        }
    }
    update();
}

void BoardWidget::set_check_square(std::optional<eng::Square> square) {
    if (square.has_value() && !square->is_valid()) {
        square.reset();
    }

    check_square_ = square;
    update();
}

void BoardWidget::set_last_move(std::optional<eng::Move> move) {
    if (move.has_value() && move->is_valid() && !move->is_null()) {
        highlighted_move_ = SquarePair{.from = move->from(), .to = move->to()};
    } else {
        highlighted_move_.reset();
    }
    if (move && highlighted_move_ && position_changed_ && motion_enabled_ && !dropping_ &&
        move_animation_) {
        const eng::Piece moving_piece = previous_position_.piece_on(move->from());
        const eng::Piece destination_piece = position_.piece_on(move->to());
        const int duration =
            style()->styleHint(QStyle::SH_Widget_Animation_Duration, nullptr, this);
        auto replay = previous_position_;
        eng::StateInfo state;
        if (!moving_piece.is_none() && !destination_piece.is_none() && duration > 0 &&
            replay.make_move(*move, state) && replay.to_fen() == position_.to_fen()) {
            animated_move_ = move;
            animation_progress_ = 0.0;
            move_animation_->setDuration(std::min(duration, kMoveDurationMs));
            move_animation_->start();
        }
    }
    position_changed_ = false;
    update();
}

void BoardWidget::set_motion_enabled(bool enabled) {
    motion_enabled_ = enabled;
    if (!motion_enabled_ && move_animation_ != nullptr) {
        move_animation_->stop();
        animated_move_.reset();
        animation_progress_ = 1.0;
        update();
    }
}

bool BoardWidget::is_move_animation_running() const noexcept {
    return move_animation_ != nullptr && move_animation_->state() == QAbstractAnimation::Running;
}

void BoardWidget::clear_interaction() {
    unsetCursor();
    selected_square_.reset();
    pressed_square_.reset();
    hover_square_.reset();
    check_square_.reset();
    highlighted_move_.reset();
    legal_destinations_.clear();
    dragging_ = false;
}

QSize BoardWidget::sizeHint() const { return QSize{kPreferredBoardSize, kPreferredBoardSize}; }

QSize BoardWidget::minimumSizeHint() const { return QSize{kMinimumBoardSize, kMinimumBoardSize}; }

void BoardWidget::paintEvent(QPaintEvent* event) {
    QPainter painter(this);
    painter.setClipRect(event->rect());
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const BoardGeometry geometry{rect(), bottom_color_};
    const QRect board = geometry.board_rect();
    painter.fillRect(rect(), palette().window());
    if (board.isEmpty()) {
        return;
    }

    draw_board(painter, geometry);
    draw_highlights(painter, geometry);
    draw_pieces(painter, geometry);
    draw_coordinates(painter, geometry);
    draw_keyboard_focus(painter, geometry);
    painter.setPen(QPen{QColor{0, 0, 0, 52}, 1});
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(QRectF{board}.adjusted(0.5, 0.5, -0.5, -0.5));
}

void BoardWidget::mousePressEvent(QMouseEvent* event) {
    if (!is_left_button(event)) {
        QWidget::mousePressEvent(event);
        return;
    }

    if (!playable_) {
        return;
    }
    const auto square = square_at(event->position().toPoint());
    if (!square.has_value()) {
        cancel_gesture();
        update();
        return;
    }

    focus_visible_ = false;
    focused_square_ = square;
    if (is_move_animation_running()) {
        move_animation_->stop();
        animated_move_.reset();
    }
    pressed_square_ = square;
    hover_square_ = square;
    drag_start_ = event->position().toPoint();
    drag_position_ = drag_start_;
    dragging_ = false;

    update();
}

void BoardWidget::mouseMoveEvent(QMouseEvent* event) {
    if (event == nullptr || !pressed_square_.has_value()) {
        QWidget::mouseMoveEvent(event);
        return;
    }
    const eng::Square pressed = *pressed_square_;

    drag_position_ = event->position().toPoint();
    hover_square_ = square_at(drag_position_);

    const int movement = (drag_position_ - drag_start_).manhattanLength();
    if (!dragging_ && movement >= QApplication::startDragDistance() &&
        !position_.piece_on(pressed).is_none() &&
        position_.piece_on(pressed).color() == active_side_) {
        dragging_ = true;
        setCursor(Qt::ClosedHandCursor);
        emit squareSelected(pressed.index());
    }

    update();
}

void BoardWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (!is_left_button(event)) {
        QWidget::mouseReleaseEvent(event);
        return;
    }

    const auto release_square = square_at(event->position().toPoint());
    const auto press_square = pressed_square_;
    unsetCursor();
    pressed_square_.reset();
    hover_square_.reset();

    if (!release_square.has_value()) {
        cancel_gesture();
        update();
        return;
    }

    if (dragging_) {
        dragging_ = false;
        if (press_square.has_value() && *press_square != *release_square &&
            !position_.piece_on(*press_square).is_none()) {
            const QScopedValueRollback<bool> dropping{dropping_, true};
            emit_move_gesture(*press_square, *release_square);
        }
        update();
        return;
    }

    if (!press_square.has_value() || *press_square != *release_square) {
        update();
        return;
    }

    emit squareClicked(release_square->index());
    update();
}

void BoardWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    emit boardGeometryChanged(BoardGeometry{rect(), bottom_color_}.board_rect());
}

void BoardWidget::focusInEvent(QFocusEvent* event) {
    if (!focused_square_.has_value()) {
        focused_square_ = active_king_square();
    }
    focus_visible_ =
        event->reason() == Qt::TabFocusReason || event->reason() == Qt::BacktabFocusReason;
    QWidget::focusInEvent(event);
    update();
}

void BoardWidget::keyPressEvent(QKeyEvent* event) {
    if (event == nullptr) {
        return;
    }
    switch (event->key()) {
    case Qt::Key_Left:
        move_keyboard_focus(-1, 0);
        return;
    case Qt::Key_Right:
        move_keyboard_focus(1, 0);
        return;
    case Qt::Key_Up:
        move_keyboard_focus(0, -1);
        return;
    case Qt::Key_Down:
        move_keyboard_focus(0, 1);
        return;
    case Qt::Key_Space:
    case Qt::Key_Return:
    case Qt::Key_Enter:
        focus_visible_ = true;
        if (playable_ && focused_square_.has_value()) {
            emit squareClicked(focused_square_->index());
        }
        return;
    case Qt::Key_Escape:
        if (pressed_square_ || selected_square_) {
            cancel_gesture();
        } else {
            emit interactionCancelled();
        }
        return;
    default:
        break;
    }
    QWidget::keyPressEvent(event);
}

void BoardWidget::load_piece_renderers() {
    for (int index = 0; index < eng::Piece::count; ++index) {
        piece_renderers_[index] =
            std::make_unique<QSvgRenderer>(QString::fromLatin1(kPieceResourcePaths[index]));
    }
}

void BoardWidget::draw_board(QPainter& painter, const BoardGeometry& geometry) const {
    const QRect board = geometry.board_rect();
    const int square_size = geometry.square_size();

    for (int row = 0; row < kBoardRanks; ++row) {
        for (int column = 0; column < kBoardFiles; ++column) {
            const bool light_square = ((row + column) % 2) == 0;
            const QRect square{board.left() + (column * square_size),
                               board.top() + (row * square_size), square_size, square_size};
            painter.fillRect(square, light_square ? light_square_color(palette())
                                                  : dark_square_color(palette()));
        }
    }
}

QColor BoardWidget::square_fill_color(eng::Square square) const {
    const bool light = ((square.file().index() + square.rank().index()) % 2) != 0;
    QColor fill = light ? light_square_color(palette()) : dark_square_color(palette());
    if (highlighted_move_.has_value() &&
        (highlighted_move_->from == square || highlighted_move_->to == square)) {
        fill = composite_color(fill, last_move_color());
    }
    if (check_square_ == square) {
        fill = composite_color(fill, check_square_color());
    }
    if (selected_square_ == square) {
        fill = composite_color(fill, selected_square_color(palette()));
    }
    if (dragging_ && hover_square_ == square) {
        fill = composite_color(fill, hover_square_color());
    }
    return fill;
}

void BoardWidget::draw_coordinates(QPainter& painter, const BoardGeometry& geometry) const {
    const QRect board = geometry.board_rect();
    const int square_size = geometry.square_size();

    const int file_inset = square_size < kCompactCellLimit ? kCompactFileInset : kCoordinateInset;
    QFont coordinate_font = font();
    coordinate_font.setBold(true);
    coordinate_font.setPixelSize(
        std::max(kCoordinateMinimumPixelSize, square_size / kCoordinateFontDivisor));
    painter.setFont(coordinate_font);
    for (int index = 0; index < eng::Square::count; ++index) {
        const eng::Square square = eng::Square::from_index(index);
        const QRect cell = geometry.square_rect(square);
        const int display_column = (cell.left() - board.left()) / square_size;
        const int display_row = (cell.top() - board.top()) / square_size;
        if (display_column != 0 && display_row != kBoardRanks - 1) {
            continue;
        }
        // Coordinates are painted after overlays/pieces, using the final tile background.
        painter.setPen(contrast_ink(square_fill_color(square)));
        if (display_row == kBoardRanks - 1) {
            painter.drawText(cell.adjusted(kCoordinateInset, 0, -file_inset, -file_inset),
                             Qt::AlignRight | Qt::AlignBottom,
                             QString{QChar{static_cast<char16_t>('a' + square.file().index())}});
        }
        if (display_column == 0) {
            painter.drawText(cell.adjusted(kCoordinateInset, kCoordinateInset, 0, 0),
                             Qt::AlignLeft | Qt::AlignTop,
                             QString::number(square.rank().index() + 1));
        }
    }
}

void BoardWidget::draw_highlights(QPainter& painter, const BoardGeometry& geometry) const {
    const int square_size = geometry.square_size();
    const auto fill_square = [&](eng::Square square, QColor color) {
        painter.fillRect(geometry.square_rect(square), color);
    };
    const auto ink_for = [this](eng::Square square) {
        return contrast_ink(square_fill_color(square));
    };

    if (highlighted_move_.has_value()) {
        fill_square(highlighted_move_->from, last_move_color());
        fill_square(highlighted_move_->to, last_move_color());
        for (const auto square : {highlighted_move_->from, highlighted_move_->to}) {
            const QRectF cell{geometry.square_rect(square)};
            const auto corner = cell.topRight();
            const auto length = square_size / kLastMoveCornerDivisor;
            painter.setBrush(ink_for(square));
            painter.setPen(Qt::NoPen);
            painter.drawPolygon(
                QPolygonF{corner, corner - QPointF(length, 0), corner + QPointF(0, length)});
        }
    }

    if (check_square_.has_value()) {
        fill_square(*check_square_, check_square_color());
        const QRect cell = geometry.square_rect(*check_square_).adjusted(2, 2, -3, -3);
        painter.setPen(QPen{ink_for(*check_square_), 2, Qt::DashLine});
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(cell);
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    for (const auto destination : legal_destinations_) {
        const QRect destination_rect = geometry.square_rect(destination);
        const eng::Piece target_piece = position_.piece_on(destination);
        const bool en_passant =
            selected_square_ && destination == position_.en_passant_square() &&
            position_.piece_on(*selected_square_).type() == eng::PieceType::Pawn &&
            selected_square_->file() != destination.file();
        if (target_piece.is_none() && !en_passant) {
            const int diameter =
                std::max(kLegalQuietHintMinimumDiameter, square_size / kLegalQuietHintDivisor);
            const QPointF center = QRectF{destination_rect}.center();
            painter.setPen(Qt::NoPen);
            auto ink = ink_for(destination);
            ink.setAlpha(high_contrast() ? 255 : 164);
            painter.setBrush(ink);
            painter.drawEllipse(center, diameter / 2.0, diameter / 2.0);
        } else {
            const int inset = std::max(kLegalCaptureHintMinimumInset,
                                       square_size / kLegalCaptureHintInsetDivisor);
            auto ink = ink_for(destination);
            ink.setAlpha(high_contrast() ? 255 : 176);
            painter.setPen(
                QPen{ink, static_cast<qreal>(std::max(kMinimumCaptureHintPenWidth,
                                                      square_size / kCaptureHintPenDivisor))});
            painter.setBrush(Qt::NoBrush);
            painter.drawEllipse(destination_rect.adjusted(inset, inset, -inset, -inset));
        }
    }
    painter.restore();

    if (selected_square_.has_value()) {
        const QRect selected_rect = geometry.square_rect(*selected_square_);
        painter.fillRect(selected_rect, selected_square_color(palette()));
        painter.setPen(QPen{ink_for(*selected_square_), 2});
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(selected_rect.adjusted(2, 2, -3, -3));
    }

    if (hover_square_.has_value() && dragging_) {
        fill_square(*hover_square_, hover_square_color());
    }
}

void BoardWidget::draw_pieces(QPainter& painter, const BoardGeometry& geometry) const {
    const int square_size = geometry.square_size();
    for (int square_index = 0; square_index < eng::Square::count; ++square_index) {
        const eng::Square square = eng::Square::from_index(square_index);
        const eng::Piece piece = position_.piece_on(square);
        if (piece.is_none()) {
            continue;
        }
        if (dragging_ && pressed_square_.has_value() && *pressed_square_ == square) {
            continue;
        }
        if (animated_move_ && animated_move_->is_castling() &&
            piece.type() == eng::PieceType::Rook && square.rank() == animated_move_->to().rank() &&
            square.file().index() == (animated_move_->to().file().index() == 6 ? 5 : 3)) {
            const int dx = square.file().index() == 5 ? 2 : -3;
            const int direction = bottom_color_ == eng::Color::White ? 1 : -1;
            draw_piece(painter, piece,
                       geometry.square_rect(square).translated(
                           qRound((1.0 - animation_progress_) * direction * dx * square_size), 0));
            continue;
        }
        if (animated_move_.has_value() && animated_move_->to() == square) {
            continue;
        }

        draw_piece(painter, piece, geometry.square_rect(square));
    }

    if (dragging_ && pressed_square_.has_value()) {
        const eng::Piece dragged_piece = position_.piece_on(*pressed_square_);
        if (!dragged_piece.is_none()) {
            const int side = square_size;
            const QRect drag_rect{drag_position_.x() - (side / 2), drag_position_.y() - (side / 2),
                                  side, side};
            draw_piece(painter, dragged_piece, drag_rect, kDragPieceOpacity);
        }
    }

    if (!dragging_ && animated_move_.has_value()) {
        const eng::Piece moving_piece = animated_move_->is_promotion() && animation_progress_ < 0.85
                                            ? previous_position_.piece_on(animated_move_->from())
                                            : position_.piece_on(animated_move_->to());
        if (!moving_piece.is_none()) {
            const QRect from = geometry.square_rect(animated_move_->from());
            const QRect destination = geometry.square_rect(animated_move_->to());
            const QPointF top_left =
                QPointF{from.topLeft()} +
                ((QPointF{destination.topLeft()} - QPointF{from.topLeft()}) * animation_progress_);
            draw_piece(painter, moving_piece,
                       QRect{top_left.toPoint(), QSize{square_size, square_size}});
        }
    }
}

void BoardWidget::draw_keyboard_focus(QPainter& painter, const BoardGeometry& geometry) const {
    if (!hasFocus() || !focus_visible_ || !focused_square_ || focused_square_ == selected_square_) {
        return;
    }
    const auto cell = geometry.square_rect(*focused_square_).adjusted(3, 3, -4, -4);
    painter.setPen(QPen{contrast_ink(square_fill_color(*focused_square_)), 2, Qt::DotLine});
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(cell, 4, 4);
}

void BoardWidget::draw_piece(QPainter& painter, eng::Piece piece, QRect square_rect,
                             qreal opacity) const {
    // Reserve room for the minimum-size file glyph even on a 40-point tile.
    const int inset = std::max(kCoordinateInset, qRound(square_rect.width() * kPieceInsetRatio));
    const QRect piece_rect = square_rect.adjusted(inset, inset, -inset, -inset);
    const QPixmap pixmap = piece_pixmap(piece, piece_rect.size());

    painter.save();
    painter.setOpacity(opacity);
    if (!pixmap.isNull()) {
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawPixmap(piece_rect, pixmap);
    }
    painter.restore();
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void BoardWidget::emit_move_gesture(eng::Square from_square, eng::Square to_square) {
    emit moveGestureCompleted(from_square.index(), to_square.index());
}

std::optional<eng::Square> BoardWidget::square_at(QPoint point) const {
    return BoardGeometry{rect(), bottom_color_}.square_at(point);
}

eng::Square BoardWidget::accessible_square_at(int index) const noexcept {
    if (index < 0 || index >= eng::Square::count) {
        return eng::Square{};
    }
    const BoardGeometry geometry{rect(), bottom_color_};
    const QRect board = geometry.board_rect();
    const int side = geometry.square_size();
    if (board.isEmpty() || side <= 0) {
        return eng::Square{};
    }
    const int row = index / kBoardFiles;
    const int column = index % kBoardFiles;
    return geometry
        .square_at(QPoint{board.left() + (column * side) + (side / 2),
                          board.top() + (row * side) + (side / 2)})
        .value_or(eng::Square{});
}

int BoardWidget::accessible_index_of(eng::Square square) const noexcept {
    if (!square.is_valid()) {
        return -1;
    }
    const BoardGeometry geometry{rect(), bottom_color_};
    const QRect board = geometry.board_rect();
    const QRect cell = geometry.square_rect(square);
    const int side = geometry.square_size();
    if (board.isEmpty() || cell.isEmpty() || side <= 0) {
        return -1;
    }
    const int row = (cell.top() - board.top()) / side;
    const int column = (cell.left() - board.left()) / side;
    return (row * kBoardFiles) + column;
}

QString BoardWidget::accessible_square_name(int index) const {
    const eng::Square square = accessible_square_at(index);
    if (!square.is_valid()) {
        return {};
    }
    QStringList details{square_name(square), piece_name(position_.piece_on(square))};
    if (selected_square_ == square) {
        details.push_back(tr("selected"));
    }
    if (std::ranges::find(legal_destinations_, square) != legal_destinations_.end()) {
        details.push_back(tr("legal destination"));
    }
    if (check_square_ == square) {
        details.push_back(tr("in check"));
    }
    if (highlighted_move_.has_value() &&
        (highlighted_move_->from == square || highlighted_move_->to == square)) {
        details.push_back(tr("last move"));
    }
    return details.join(QStringLiteral(", "));
}

QRect BoardWidget::accessible_square_rect(int index) const {
    const eng::Square square = accessible_square_at(index);
    if (!square.is_valid()) {
        return {};
    }
    const QRect local = BoardGeometry{rect(), bottom_color_}.square_rect(square);
    return QRect{mapToGlobal(local.topLeft()), local.size()};
}

bool BoardWidget::accessible_square_selected(int index) const noexcept {
    return selected_square_ == accessible_square_at(index);
}

bool BoardWidget::accessible_square_focused(int index) const noexcept {
    return focused_square_ == accessible_square_at(index);
}

void BoardWidget::activate_accessible_square(int index) {
    focus_accessible_square(index);
    const eng::Square square = accessible_square_at(index);
    if (!square.is_valid()) {
        return;
    }
    if (playable_) {
        emit squareClicked(square.index());
    }
}

void BoardWidget::focus_accessible_square(int index) {
    const eng::Square square = accessible_square_at(index);
    if (!square.is_valid()) {
        return;
    }
    focused_square_ = square;
    setFocus(Qt::OtherFocusReason);
    focus_visible_ = true;
    update();
}

std::optional<eng::Square> BoardWidget::active_king_square() const noexcept {
    if (!eng::is_valid_color(active_side_)) {
        return std::nullopt;
    }
    const auto kings = position_.pieces(active_side_, eng::PieceType::King);
    for (int index = 0; index < eng::Square::count; ++index) {
        const eng::Square square = eng::Square::from_index(index);
        if ((kings & eng::square_bb(square)) != 0U) {
            return square;
        }
    }
    return std::nullopt;
}

void BoardWidget::move_keyboard_focus(int screen_file_delta, int screen_rank_delta) {
    focus_visible_ = true;
    if (!focused_square_.has_value()) {
        focused_square_ = active_king_square();
    }
    if (!focused_square_.has_value()) {
        return;
    }
    const BoardGeometry geometry{rect(), bottom_color_};
    const QRect cell = geometry.square_rect(*focused_square_);
    const int side = geometry.square_size();
    if (cell.isEmpty() || side <= 0) {
        return;
    }
    const QPoint next_point =
        cell.center() + QPoint{screen_file_delta * side, screen_rank_delta * side};
    if (const auto next = geometry.square_at(next_point); next.has_value()) {
        focused_square_ = next;
        QAccessibleEvent focus{this, QAccessible::Focus};
        QAccessible::updateAccessibility(&focus);
        update();
    }
}

QPixmap BoardWidget::piece_pixmap(eng::Piece piece, QSize logical_size) const {
    if (piece.is_none() || logical_size.isEmpty()) {
        return {};
    }

    const qreal dpr = devicePixelRatioF();
    const QSize pixel_size =
        QSize{std::max(1, static_cast<int>(std::ceil(logical_size.width() * dpr))),
              std::max(1, static_cast<int>(std::ceil(logical_size.height() * dpr)))};
    const QString cache_key = QStringLiteral("%1:%2x%3@%4")
                                  .arg(piece.index())
                                  .arg(pixel_size.width())
                                  .arg(pixel_size.height())
                                  .arg(device_ratio_key(dpr));

    if (const QPixmap* cached = pixmap_cache_.object(cache_key); cached != nullptr) {
        return *cached;
    }

    QPixmap pixmap{pixel_size};

    pixmap.fill(Qt::transparent);

    QPainter pixmap_painter{&pixmap};
    pixmap_painter.setRenderHint(QPainter::Antialiasing, true);
    pixmap_painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const auto& renderer = piece_renderers_[piece.index()];
    if (renderer != nullptr && renderer->isValid()) {
        renderer->render(&pixmap_painter, QRectF{pixmap.rect()});
    } else {
        pixmap_painter.setPen(QPen{board_border_color(), 2});
        pixmap_painter.setBrush(piece.color() == eng::Color::White ? Qt::white : Qt::black);
        const QRectF fallback_rect{QPointF{4.0, 4.0},
                                   QSizeF{std::max(1.0, pixel_size.width() - 8.0),
                                          std::max(1.0, pixel_size.height() - 8.0)}};
        pixmap_painter.drawEllipse(fallback_rect);
    }

    pixmap_painter.end();
    pixmap.setDevicePixelRatio(dpr);
    const qint64 bytes = static_cast<qint64>(pixmap.width()) * pixmap.height() * 4;
    const int cost = static_cast<int>(std::min<qint64>((bytes + 1023) / 1024, (16 * 1024) + 1));
    // QCache takes ownership, including deleting entries that exceed its cost limit.
    // QCache takes ownership of the allocated pixmap.
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    pixmap_cache_.insert(cache_key, new QPixmap{pixmap}, cost);
    return pixmap;
}
