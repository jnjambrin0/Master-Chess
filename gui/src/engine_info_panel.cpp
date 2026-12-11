#include "engine_info_panel.hpp"

#include <QAction>
#include <QEvent>
#include <QFont>
#include <QGridLayout>
#include <QLabel>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStyle>
#include <QTime>
#include <QVBoxLayout>
#include <QVector>

#include <algorithm>

namespace {

constexpr int kGraphMinHeight = 96;
constexpr int kGraphPreferredHeight = 126;
constexpr int kGraphPadding = 10;
constexpr qsizetype kGraphMaxPoints = 160;
constexpr int kGraphPointRadius = 3;
constexpr int kGraphLineWidth = 2;
constexpr int kLogMaxBlocks = 220;
constexpr int kMetricValueMinWidth = 72;
constexpr int kCompactPanelWidth = 200;
constexpr qsizetype kMaxLogDetailLength = 220;
constexpr int kPanelLeftMargin = 12;
constexpr int kPanelSpacing = 10;
constexpr int kMetricHorizontalSpacing = 10;
constexpr int kMetricVerticalSpacing = 5;
constexpr int kPvMinHeight = 48;
constexpr int kLogMinHeight = 104;

[[nodiscard]] QLabel* metric_label(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent); // NOLINT(cppcoreguidelines-owning-memory)
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

[[nodiscard]] QLabel* metric_value(QWidget* parent) {
    auto* label =
        new QLabel(QStringLiteral("-"), parent); // NOLINT(cppcoreguidelines-owning-memory)
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    label->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    label->setMinimumWidth(kMetricValueMinWidth);
    return label;
}

[[nodiscard]] QString clipped_detail(QString detail) {
    detail.replace(QLatin1Char('\n'), QLatin1Char(' '));
    detail.replace(QLatin1Char('\r'), QLatin1Char(' '));
    if (detail.size() > kMaxLogDetailLength) {
        detail.truncate(kMaxLogDetailLength);
        detail.append(QStringLiteral("..."));
    }
    return detail.trimmed();
}

} // namespace

class EvaluationGraphWidget final : public QWidget {
  public:
    explicit EvaluationGraphWidget(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumHeight(kGraphMinHeight);
        setObjectName(QStringLiteral("evaluationGraph"));
        setAccessibleName(EngineInfoPanel::tr("Evaluation graph"));
        setAccessibleDescription(EngineInfoPanel::tr("No evaluation samples"));
    }
    ~EvaluationGraphWidget() override = default;
    EvaluationGraphWidget(const EvaluationGraphWidget&) = delete;
    EvaluationGraphWidget& operator=(const EvaluationGraphWidget&) = delete;
    EvaluationGraphWidget(EvaluationGraphWidget&&) = delete;
    EvaluationGraphWidget& operator=(EvaluationGraphWidget&&) = delete;

    [[nodiscard]] QSize sizeHint() const override {
        return QSize{kCompactPanelWidth, kGraphPreferredHeight};
    }

    void clear_points() {
        scores_.clear();
        scale_cp_ = 100;
        setAccessibleDescription(EngineInfoPanel::tr("No evaluation samples"));
        update();
    }

    void append_score(int score_cp) {
        setAccessibleDescription(
            EngineInfoPanel::tr("Latest evaluation: %1 pawns, from White's perspective")
                .arg(gui::format_evaluation_cp(score_cp)));
        scores_.push_back(std::clamp(score_cp, -gui::evaluation_graph_score_limit_cp,
                                     gui::evaluation_graph_score_limit_cp));
        if (scores_.size() > kGraphMaxPoints) {
            scores_.remove(0, scores_.size() - kGraphMaxPoints);
        }
        scale_cp_ = 100;
        for (const int score : scores_) {
            scale_cp_ = std::max(scale_cp_, std::abs(score));
        }
        update();
    }

  protected:
    void paintEvent(QPaintEvent* event) override {
        (void)event;
        QPainter painter{this};
        painter.setRenderHint(QPainter::Antialiasing, true);

        painter.fillRect(rect(), palette().base());
        painter.setPen(palette().text().color());
        if (scores_.empty()) {
            painter.drawText(rect(), Qt::AlignCenter, EngineInfoPanel::tr("No evaluation yet"));
            return;
        }
        const QString upper = gui::format_evaluation_cp(scale_cp_);
        const int axis_width = fontMetrics().horizontalAdvance(upper) + kGraphPadding;
        const QRect plot =
            rect().adjusted(axis_width, kGraphPadding, -kGraphPadding, -kGraphPadding);
        const int zero_y = plot.center().y();
        const auto axis_label = [&](int y, const QString& text) {
            const QRect label{0, y - kGraphPadding, axis_width - 5, 2 * kGraphPadding};
            painter.drawText(label, Qt::AlignVCenter | Qt::AlignRight, text);
        };
        axis_label(plot.top(), upper);
        axis_label(zero_y, QStringLiteral("0"));
        axis_label(plot.bottom(), gui::format_evaluation_cp(-scale_cp_));
        painter.setPen(QPen{palette().mid().color(), 1, Qt::DashLine});
        painter.drawLine(plot.left(), zero_y, plot.right(), zero_y);

        if (scores_.size() == 1) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(palette().text());
            painter.drawEllipse(point_for_index(0, plot), kGraphPointRadius, kGraphPointRadius);
            return;
        }

        QPainterPath path;
        path.moveTo(point_for_index(0, plot));
        for (qsizetype index = 1; index < scores_.size(); ++index) {
            path.lineTo(point_for_index(index, plot));
        }
        // The system accent can be too dim against Base in dark appearance.
        // Text is the native high-contrast foreground role for this surface.
        painter.setPen(QPen{palette().text().color(), kGraphLineWidth});
        auto fill = path;
        fill.lineTo(plot.right(), zero_y);
        fill.lineTo(plot.left(), zero_y);
        fill.closeSubpath();
        auto accent = palette().accent().color();
        accent.setAlpha(66);
        painter.fillPath(fill, accent);
        painter.drawPath(path);
        painter.setBrush(palette().text());
        painter.drawEllipse(point_for_index(scores_.size() - 1, plot), kGraphPointRadius,
                            kGraphPointRadius);
    }

  private:
    [[nodiscard]] QPointF point_for_index(qsizetype index, QRect plot) const {
        const auto x_ratio = scores_.size() <= 1 ? 0.0
                                                 : static_cast<double>(index) /
                                                       (static_cast<double>(scores_.size()) - 1.0);
        const auto y_ratio =
            (static_cast<double>(scores_.at(index)) + scale_cp_) / (2.0 * scale_cp_);
        const double point_x = plot.left() + (x_ratio * plot.width());
        const double point_y = plot.bottom() - (y_ratio * plot.height());
        return QPointF{point_x, point_y};
    }

    int scale_cp_{100};
    QVector<int> scores_;
};

// NOLINTBEGIN(cppcoreguidelines-owning-memory, cppcoreguidelines-prefer-member-initializer)
EngineInfoPanel::EngineInfoPanel(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("engineInfoPanel"));
    setAccessibleName(tr("Engine analysis panel"));
    setMinimumWidth(kCompactPanelWidth);

    auto* root = new QVBoxLayout(this); // NOLINT(cppcoreguidelines-owning-memory)
    root->setContentsMargins(kPanelLeftMargin, kPanelLeftMargin, kPanelLeftMargin,
                             kPanelLeftMargin);
    root->setSpacing(kPanelSpacing);

    auto* title =
        new QLabel(tr("Evaluation · White"), this); // NOLINT(cppcoreguidelines-owning-memory)
    headings_.append(title);
    QFont title_font = title->font();
    title_font.setBold(true);
    title->setFont(title_font);
    analysis_button_ = new QPushButton(this);
    root->addWidget(analysis_button_);
    root->addWidget(title);

    auto* grid = new QGridLayout(); // NOLINT(cppcoreguidelines-owning-memory)
    grid->setColumnStretch(1, 1);
    grid->setHorizontalSpacing(kMetricHorizontalSpacing);
    grid->setVerticalSpacing(kMetricVerticalSpacing);

    state_value_ = metric_value(this);
    depth_value_ = metric_value(this);
    nodes_value_ = metric_value(this);
    nps_value_ = metric_value(this);
    hashfull_value_ = metric_value(this);

    int row = 0;
    headings_.append(metric_label(tr("State"), this));
    grid->addWidget(headings_.last(), row, 0);
    grid->addWidget(state_value_, row++, 1);
    headings_.append(metric_label(tr("Depth"), this));
    grid->addWidget(headings_.last(), row, 0);
    grid->addWidget(depth_value_, row++, 1);
    headings_.append(metric_label(tr("Nodes"), this));
    grid->addWidget(headings_.last(), row, 0);
    grid->addWidget(nodes_value_, row++, 1);
    headings_.append(metric_label(tr("NPS"), this));
    grid->addWidget(headings_.last(), row, 0);
    grid->addWidget(nps_value_, row++, 1);
    headings_.append(metric_label(tr("Hash"), this));
    grid->addWidget(headings_.last(), row, 0);
    grid->addWidget(hashfull_value_, row++, 1);

    graph_ = new EvaluationGraphWidget(this); // NOLINT(cppcoreguidelines-owning-memory)
    graph_->setMaximumHeight(kGraphPreferredHeight);
    root->addWidget(graph_);

    auto* pv_title =
        new QLabel(tr("Principal variation"), this); // NOLINT(cppcoreguidelines-owning-memory)
    headings_.append(pv_title);
    pv_title->setFont(title_font);
    root->addWidget(pv_title);
    pv_value_ = new QLabel(QStringLiteral("-"), this); // NOLINT(cppcoreguidelines-owning-memory)
    pv_value_->setObjectName(QStringLiteral("principalVariation"));
    pv_value_->setTextFormat(Qt::PlainText);
    pv_value_->setWordWrap(true);
    pv_value_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pv_value_->setMinimumHeight(kPvMinHeight);
    root->addWidget(pv_value_);

    root->addLayout(grid);
    log_button_ = new QPushButton(tr("Engine log"), this);
    log_button_->setCheckable(true);
    log_button_->setIcon(QIcon::fromTheme(QStringLiteral("chevron.right"),
                                          style()->standardIcon(QStyle::SP_ArrowRight)));
    log_button_->setFlat(true);
    root->addWidget(log_button_, 0, Qt::AlignLeft);

    log_ = new QPlainTextEdit(this); // NOLINT(cppcoreguidelines-owning-memory)
    log_->setReadOnly(true);
    log_->setMaximumBlockCount(kLogMaxBlocks);
    log_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    log_->setMinimumHeight(kLogMinHeight);
    log_->setAccessibleName(log_button_->text());
    log_->hide();
    connect(log_button_, &QPushButton::toggled, this, [this](bool visible) {
        log_button_->setIcon(visible
                                 ? QIcon::fromTheme(QStringLiteral("chevron.down"),
                                                    style()->standardIcon(QStyle::SP_ArrowDown))
                                 : QIcon::fromTheme(QStringLiteral("chevron.right"),
                                                    style()->standardIcon(QStyle::SP_ArrowRight)));
        log_->setVisible(visible);
    });
    root->addWidget(log_);
    root->addStretch(1);

    clear_for_new_game();
}
// NOLINTEND(cppcoreguidelines-owning-memory, cppcoreguidelines-prefer-member-initializer)

void EngineInfoPanel::set_analysis_action(QAction* action) {
    const auto refresh = [this, action]() {
        analysis_button_->setText(action->text());
        analysis_button_->setIcon(action->icon());
        analysis_button_->setEnabled(action->isEnabled());
    };
    connect(action, &QAction::changed, this, refresh);
    connect(analysis_button_, &QPushButton::clicked, action, &QAction::trigger);
    refresh();
}

void EngineInfoPanel::clear_position() {
    reset_metrics();
    variations_.clear();
    graph_->clear_points();
}

void EngineInfoPanel::clear_for_new_game() {
    clear_position();
    log_->clear();
}

void EngineInfoPanel::begin_search(const QString& label) {
    clear_position();
    append_log_line(QStringLiteral("Search: %1").arg(label));
}

void EngineInfoPanel::set_engine_state(EngineController::State state) {
    engine_state_ = state;
    if (state_value_ != nullptr) {
        state_value_->setText(gui::engine_state_text(state));
    }
}

void EngineInfoPanel::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() != QEvent::LanguageChange) {
        return;
    }
    const QStringList captions{
        tr("Evaluation · White"), tr("State"), tr("Depth"), tr("Nodes"), tr("NPS"), tr("Hash"),
        tr("Principal variation")};
    log_button_->setText(tr("Engine log"));
    log_->setAccessibleName(log_button_->text());
    for (qsizetype index = 0; index < headings_.size(); ++index) {
        headings_[index]->setText(captions[index]);
    }
    setAccessibleName(tr("Engine analysis panel"));
    graph_->setAccessibleName(tr("Evaluation graph"));
    set_engine_state(engine_state_);
    graph_->update();
}

void EngineInfoPanel::append_samples(const QList<int>& samples) {
    for (int score : samples) {
        graph_->append_score(score);
    }
}

void EngineInfoPanel::record_search_info(const EngineController::SearchInfo& info,
                                         eng::Color side_to_move, bool sample) {
    const auto display = gui::evaluation_display_from_search_info(info, side_to_move);
    if (sample) {
        append_score_to_graph(graph_, display, info.multipv);
    }
    if (info.multipv == 1) {
        update_depth_and_counters(info);
    }
    update_pv(info);
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void EngineInfoPanel::append_engine_event(const QString& event_type, const QString& detail) {
    if (!should_log_event(event_type, detail)) {
        return;
    }
    append_log_line(format_event_line(event_type, detail));
}

void EngineInfoPanel::reset_metrics() {
    if (depth_value_ != nullptr) {
        depth_value_->setText(QStringLiteral("-"));
    }
    if (nodes_value_ != nullptr) {
        nodes_value_->setText(QStringLiteral("-"));
    }
    if (nps_value_ != nullptr) {
        nps_value_->setText(QStringLiteral("-"));
    }
    if (hashfull_value_ != nullptr) {
        hashfull_value_->setText(QStringLiteral("-"));
    }
    if (pv_value_ != nullptr) {
        pv_value_->setText(QStringLiteral("-"));
    }
}

void EngineInfoPanel::append_log_line(const QString& line) {
    if (log_ == nullptr || line.trimmed().isEmpty()) {
        return;
    }
    log_->appendPlainText(QStringLiteral("%1  %2").arg(
        QTime::currentTime().toString(QStringLiteral("HH:mm:ss")), line.trimmed()));
}

QString EngineInfoPanel::format_nodes(quint64 nodes) {
    return QLocale::system().toString(static_cast<qulonglong>(nodes));
}

QString EngineInfoPanel::format_nps(qint64 nps) {
    return QLocale::system().toString(static_cast<qlonglong>(nps));
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void EngineInfoPanel::append_score_to_graph(EvaluationGraphWidget* graph,
                                            const gui::EvaluationDisplay& display, int multipv) {
    if (graph == nullptr || multipv != 1 || !display.has_graph_score) {
        return;
    }
    graph->append_score(display.graph_score_cp);
}

void EngineInfoPanel::update_depth_and_counters(const EngineController::SearchInfo& info) {
    if (info.depth >= 0) {
        depth_value_->setText(info.seldepth >= 0
                                  ? QStringLiteral("%1 / %2").arg(info.depth).arg(info.seldepth)
                                  : QString::number(info.depth));
    }
    if (info.nodes > 0U) {
        nodes_value_->setText(format_nodes(info.nodes));
    }
    if (info.nps >= 0) {
        nps_value_->setText(format_nps(info.nps));
    }
    if (info.hashfull >= 0) {
        hashfull_value_->setText(QStringLiteral("%1/1000").arg(info.hashfull));
    }
}

void EngineInfoPanel::update_pv(const EngineController::SearchInfo& info) {
    if (!info.pv.isEmpty()) {
        variations_.insert(info.multipv, info.pv.join(QLatin1Char(' ')));
        QStringList lines;
        for (auto it = variations_.cbegin(); it != variations_.cend(); ++it) {
            lines.append(variations_.size() == 1 && it.key() == 1
                             ? it.value()
                             : QStringLiteral("%1.  %2").arg(it.key()).arg(it.value()));
        }
        pv_value_->setText(lines.join(QLatin1Char('\n')));
    }
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
bool EngineInfoPanel::should_log_event(const QString& event_type, const QString& detail) {
    const QString trimmed = detail.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }
    if (event_type == QStringLiteral("stdout")) {
        return !trimmed.startsWith(QStringLiteral("info ")) &&
               !trimmed.startsWith(QStringLiteral("option "));
    }
    return true;
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
QString EngineInfoPanel::format_event_line(const QString& event_type, const QString& detail) {
    const QString clipped = clipped_detail(detail);
    if (event_type == QStringLiteral("command")) {
        return QStringLiteral("> %1").arg(clipped);
    }
    if (event_type == QStringLiteral("stdout")) {
        return QStringLiteral("< %1").arg(clipped);
    }
    if (event_type == QStringLiteral("stderr")) {
        return QStringLiteral("stderr: %1").arg(clipped);
    }
    if (event_type == QStringLiteral("state")) {
        return QStringLiteral("State: %1").arg(clipped);
    }
    if (event_type == QStringLiteral("error")) {
        return QStringLiteral("Error: %1").arg(clipped);
    }
    return QStringLiteral("%1: %2").arg(event_type, clipped);
}
