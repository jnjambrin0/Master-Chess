#include "board_viewport.hpp"

#include "board_widget.hpp"
#include "evaluation_bar_widget.hpp"

#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QResizeEvent>

#include <algorithm>

namespace {
class TurnLabel final : public QLabel {
  public:
    using QLabel::QLabel;

  protected:
    void paintEvent(QPaintEvent* event) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        auto accent = palette().accent().color();
        accent.setAlpha(36);
        painter.setPen(Qt::NoPen);
        painter.setBrush(accent);
        painter.drawRoundedRect(rect(), 8, 8);
        painter.end();
        QLabel::paintEvent(event);
    }
};

class PlayerNameLabel final : public QLabel {
  public:
    using QLabel::QLabel;
    void fit_name() {
        setText(fontMetrics().elidedText(accessibleName(), Qt::ElideRight, width()));
    }

  protected:
    void resizeEvent(QResizeEvent* event) override {
        QLabel::resizeEvent(event);
        fit_name();
    }
};
constexpr int kBoardDimension = 8;
constexpr int kBarGap = 8;
constexpr int kMinimumViewport = 160;
} // namespace

BoardViewport::BoardViewport(QWidget* parent)
    : QWidget(parent),
      // Both widgets are owned by this QObject parent.
      // NOLINTBEGIN(cppcoreguidelines-owning-memory)
      board_{new BoardWidget(this)}, evaluation_bar_{new EvaluationBarWidget(this)} {
    // NOLINTEND(cppcoreguidelines-owning-memory)
    setMinimumSize(kMinimumViewport, kMinimumViewport);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void BoardViewport::show_players() {
    for (auto& player : players_) {
        const auto prefix = &player == &players_.front() ? QStringLiteral("boardTop")
                                                         : QStringLiteral("boardBottom");
        player.row = new QWidget(this);
        auto* layout = new QHBoxLayout(player.row);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(7);
        player.icon = new QLabel(player.row);
        player.icon->setFixedSize(23, 23);
        player.name = new PlayerNameLabel(player.row);
        player.name->setObjectName(prefix + QStringLiteral("Player"));
        player.name->setTextFormat(Qt::PlainText);
        player.name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        auto font = player.name->font();
        font.setPointSizeF(font.pointSizeF() + 1);
        font.setWeight(QFont::DemiBold);
        player.name->setFont(font);
        player.turn = new TurnLabel(player.row);
        player.turn->setContentsMargins(8, 2, 8, 2);
        player.turn->setAlignment(Qt::AlignCenter);
        player.turn->setTextFormat(Qt::PlainText);
        player.clock = new QLabel(player.row);
        player.clock->setTextFormat(Qt::PlainText);
        player.clock->setObjectName(prefix + QStringLiteral("Clock"));
        auto clock = QFontDatabase::systemFont(QFontDatabase::FixedFont);
        clock.setPointSizeF(font.pointSizeF() + 2);
        clock.setBold(true);
        player.clock->setFont(clock);
        layout->addWidget(player.icon);
        layout->addWidget(player.name, 1);
        layout->addWidget(player.turn, 0, Qt::AlignVCenter);
        layout->addWidget(player.clock);
    }
    arrange();
}

void BoardViewport::set_player(bool bottom, eng::Color color, const QString& name,
                               const QString& clock, const QString& turn) {
    auto& player = players_[bottom ? 1 : 0];
    if (player.color == color && player.full_name == name && player.turn->text() == turn &&
        player.clock->text() == clock) {
        return;
    }
    player.color = color;
    player.full_name = name;
    player.name->setAccessibleName(name);
    player.turn->setText(turn);
    player.turn->setVisible(!turn.isEmpty());
    player.clock->setVisible(!clock.isEmpty());
    player.clock->setText(clock);
    refresh_player(player);
}

void BoardViewport::refresh_player(Player& player) {
    if (!player.row || player.color == eng::Color::None) {
        return;
    }
    player.icon->setPixmap(
        board_->piece_image(eng::Piece::make(player.color, eng::PieceType::King), 23));
    player.row->layout()->activate();
    static_cast<PlayerNameLabel*>(player.name)->fit_name();
}

bool BoardViewport::event(QEvent* event) {
    const bool handled = QWidget::event(event);
    if (event->type() == QEvent::DevicePixelRatioChange || event->type() == QEvent::FontChange) {
        arrange();
    }
    return handled;
}

void BoardViewport::show_evaluation(bool visible) {
    if (show_bar_ == visible) {
        return;
    }
    show_bar_ = visible;
    evaluation_bar_->setVisible(visible);
    arrange();
}

void BoardViewport::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    arrange();
}

void BoardViewport::arrange() {
    const int row =
        players_[0].row ? std::max(height() < 500 ? 30 : 40, fontMetrics().height() + 10) : 0;
    const int bar_width = evaluation_bar_->sizeHint().width();
    const int gutter = show_bar_ ? bar_width + kBarGap : 0;
    const int available = std::max(0, std::min(height() - 2 * row, width() - gutter));
    const int side = (available / kBoardDimension) * kBoardDimension;
    const int left = (width() - side - gutter) / 2;
    const int top = (height() - side) / 2;
    board_->setGeometry(left + gutter, top, side, side);
    if (show_bar_) {
        evaluation_bar_->set_reference_height(side);
        evaluation_bar_->setGeometry(left, top, bar_width, side);
    }
    if (row > 0) {
        players_[0].row->setGeometry(left + gutter, top - row, side, row);
        players_[1].row->setGeometry(left + gutter, top + side, side, row);
        for (auto& player : players_) {
            refresh_player(player);
        }
    }
}
