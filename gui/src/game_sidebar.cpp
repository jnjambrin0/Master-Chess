#include "game_sidebar.hpp"

#include "engine_info_panel.hpp"
#include "game_state.hpp"
#include "move_list_model.hpp"

#include <QAccessible>
#include <QAction>
#include <QEvent>
#include <QFont>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QSize>
#include <QSizePolicy>
#include <QStringList>
#include <QStyle>
#include <QTabWidget>
#include <QTableView>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

constexpr int kSidebarMinimumWidth = 240;
constexpr int kSideMargin = 12;
constexpr int kSimplePageTopMargin = 12;
constexpr int kSectionSpacing = 9;
constexpr int kTightSpacing = 6;
constexpr int kNavigationButtonSide = 36;

class MoveListView final : public QTableView {
  public:
    using QTableView::QTableView;

  protected:
    void keyPressEvent(QKeyEvent* event) override {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter ||
            event->key() == Qt::Key_Space) {
            emit clicked(currentIndex());
            return;
        }
        QTableView::keyPressEvent(event);
    }
#ifdef Q_OS_MACOS
    void currentChanged(const QModelIndex& current, const QModelIndex& previous) override {
        // The macOS accessible representation is a SAN list, not Qt's synthetic
        // table/header child indexing. Keep the base view behavior and notify focus
        // through the list's live focusChild(), without a table-specific child id.
        // Deliberately bypass QTableView's legacy table-child accessibility event.
        // NOLINTNEXTLINE(bugprone-parent-virtual-call)
        QAbstractItemView::currentChanged(current, previous);
        if (QAccessible::isActive() && isVisible() && hasFocus()) {
            QAccessibleEvent event{this, QAccessible::Focus};
            QAccessible::updateAccessibility(&event);
        }
    }
    void selectionChanged(const QItemSelection& selected,
                          const QItemSelection& deselected) override {
        // QTableView's override sends the incompatible synthetic table-child index.
        // NOLINTNEXTLINE(bugprone-parent-virtual-call)
        QAbstractItemView::selectionChanged(selected, deselected);
    }
#endif
};

[[nodiscard]] QLabel* section_label(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent); // NOLINT(cppcoreguidelines-owning-memory)
    QFont font = label->font();
    font.setBold(true);
    label->setFont(font);
    return label;
}

[[nodiscard]] QLabel* value_label(const QString& text, QWidget* parent) {
    auto* label = new QLabel(text, parent); // NOLINT(cppcoreguidelines-owning-memory)
    label->setTextFormat(Qt::PlainText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    label->setWordWrap(true);
    return label;
}

[[nodiscard]] QString clean_action_text(QString text) {
    text.remove(QLatin1Char('&'));
    return text.trimmed();
}

} // namespace

// NOLINTBEGIN(cppcoreguidelines-owning-memory, cppcoreguidelines-prefer-member-initializer)
GameSidebar::GameSidebar(QWidget* parent) : QWidget(parent) {
    setObjectName(QStringLiteral("gameSidebar"));
    setAccessibleName(GameSidebar::tr("Game sidebar"));
    setMinimumWidth(kSidebarMinimumWidth);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    tabs_ = new QTabWidget(this);
    tabs_->setObjectName(QStringLiteral("inspectorTabs"));
    setFocusProxy(tabs_);
    tabs_->addTab(create_simple_page(), tr("Play"));
    advanced_panel_ = new EngineInfoPanel(tabs_);
    auto* scroll = new QScrollArea(tabs_);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(advanced_panel_);
    tabs_->addTab(scroll, tr("Analysis"));
    root->addWidget(tabs_, 1);

    clear_for_new_game();
}
// NOLINTEND(cppcoreguidelines-owning-memory, cppcoreguidelines-prefer-member-initializer)

void GameSidebar::set_navigation_actions(QAction* first, QAction* previous, QAction* next,
                                         QAction* last) {
    add_navigation_button(first, QStringLiteral("backward.end.fill"));
    add_navigation_button(previous, QStringLiteral("chevron.left"));
    add_navigation_button(next, QStringLiteral("chevron.right"));
    add_navigation_button(last, QStringLiteral("forward.end.fill"));
    connect(return_button_, &QPushButton::clicked, last, &QAction::trigger);
}

void GameSidebar::set_analysis_action(QAction* action) {
    advanced_panel_->set_analysis_action(action);
}

void GameSidebar::show_analysis() { tabs_->setCurrentIndex(1); }

void GameSidebar::clear_position() { advanced_panel_->clear_position(); }

void GameSidebar::set_game_state(const GuiGameState& game) {
    return_button_->setVisible(!game.is_at_latest_ply());
    empty_hint_->setVisible(game.move_count() == 0);
    move_model_->set_game(game);
    move_table_->setVisible(game.move_count() != 0);
    const auto index = move_model_->index_for_ply(game.current_ply());
    if (move_table_->currentIndex() != index) {
        move_table_->setCurrentIndex(index);
        if (index.isValid()) {
            move_table_->scrollTo(index, QAbstractItemView::EnsureVisible);
        } else {
            move_table_->clearSelection();
            move_table_->scrollToTop();
        }
    }
}

void GameSidebar::set_game_snapshot(const GameSnapshot& snapshot) {
    if (game_status_value_ != nullptr) {
        game_status_value_->setText(snapshot.game_status.isEmpty() ? GameSidebar::tr("Ready")
                                                                   : snapshot.game_status);
    }
    if (game_detail_value_ != nullptr) {
        game_detail_value_->setText(snapshot_detail(snapshot));
    }
}

void GameSidebar::clear_for_new_game() {
    if (advanced_panel_ != nullptr) {
        advanced_panel_->clear_for_new_game();
    }
}

void GameSidebar::begin_search(const QString& label) {
    if (advanced_panel_ != nullptr) {
        advanced_panel_->begin_search(label);
    }
}

void GameSidebar::set_engine_state(EngineController::State state) {
    if (advanced_panel_ != nullptr) {
        advanced_panel_->set_engine_state(state);
    }
}

void GameSidebar::append_samples(const QList<int>& samples) {
    advanced_panel_->append_samples(samples);
}

void GameSidebar::record_search_info(const EngineController::SearchInfo& info,
                                     eng::Color side_to_move) {
    if (advanced_panel_ != nullptr) {
        advanced_panel_->record_search_info(info, side_to_move, false);
    }
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
void GameSidebar::append_engine_event(const QString& event_type, const QString& detail) {
    if (advanced_panel_ != nullptr) {
        advanced_panel_->append_engine_event(event_type, detail);
    }
}

QWidget* GameSidebar::create_simple_page() {
    auto* page = new QWidget(this);       // NOLINT(cppcoreguidelines-owning-memory)
    auto* layout = new QVBoxLayout(page); // NOLINT(cppcoreguidelines-owning-memory)
    layout->setContentsMargins(kSideMargin, kSimplePageTopMargin, kSideMargin, kSideMargin);
    layout->setSpacing(kSectionSpacing);

    game_status_value_ = section_label(GameSidebar::tr("Ready"), page);
    game_status_value_->setTextFormat(Qt::PlainText);
    game_status_value_->setWordWrap(true);
    game_detail_value_ = value_label(QStringLiteral("-"), page);
    layout->addWidget(game_status_value_);
    layout->addWidget(game_detail_value_);

    auto* navigation_title = section_label(tr("Moves"), page);
    navigation_title->setObjectName(QStringLiteral("movesTitle"));
    layout->addWidget(navigation_title);
    move_model_ = new MoveListModel(this); // NOLINT(cppcoreguidelines-owning-memory)
    move_table_ = new MoveListView(page);  // NOLINT(cppcoreguidelines-owning-memory)
    move_table_->setObjectName(QStringLiteral("moveTable"));
    move_table_->setAccessibleName(tr("Move list"));
    move_table_->setModel(move_model_);
    move_table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    move_table_->setSelectionBehavior(QAbstractItemView::SelectItems);
    move_table_->setSelectionMode(QAbstractItemView::SingleSelection);
    move_table_->setShowGrid(false);
    move_table_->setAlternatingRowColors(true);
    move_table_->setFrameShape(QFrame::NoFrame);
    move_table_->horizontalHeader()->setSectionsClickable(false);
    move_table_->horizontalHeader()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    move_table_->verticalHeader()->setDefaultSectionSize(30);
    move_table_->verticalHeader()->hide();
    move_table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    move_table_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    move_table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    connect(move_table_, &QTableView::clicked, this, [this](const QModelIndex& index) {
        if (const auto ply = move_model_->ply_for_index(index); ply.has_value()) {
            emit plyNavigationRequested(static_cast<qulonglong>(*ply));
        }
    });
    empty_hint_ = new QLabel(page); // NOLINT(cppcoreguidelines-owning-memory)
    empty_hint_->setText(
        tr("Select a piece to see its legal moves, then choose a square or drag it there."));
    empty_hint_->setAlignment(Qt::AlignCenter);
    empty_hint_->setWordWrap(true);
    empty_hint_->setMargin(15);
    layout->addWidget(empty_hint_, 1);
    layout->addWidget(move_table_, 1);
    navigation_layout_ = new QHBoxLayout; // NOLINT(cppcoreguidelines-owning-memory)
    navigation_layout_->setSpacing(kTightSpacing);
    layout->addLayout(navigation_layout_);

    return_button_ =
        new QPushButton(tr("Return to game"), page); // NOLINT(cppcoreguidelines-owning-memory)
    return_button_->setObjectName(QStringLiteral("returnToGame"));
    return_button_->hide();
    layout->addWidget(return_button_);
    return page;
}

void GameSidebar::changeEvent(QEvent* event) {
    QWidget::changeEvent(event);
    if (event->type() != QEvent::LanguageChange || tabs_ == nullptr) {
        return;
    }
    tabs_->setTabText(0, tr("Play"));
    tabs_->setTabText(1, tr("Analysis"));
    return_button_->setText(tr("Return to game"));
    empty_hint_->setText(
        tr("Select a piece to see its legal moves, then choose a square or drag it there."));
    findChild<QLabel*>(QStringLiteral("movesTitle"))->setText(tr("Moves"));
    move_table_->setAccessibleName(tr("Move list"));
    move_model_->retranslate_headers();
}

void GameSidebar::add_navigation_button(QAction* action, const QString& text) {
    if (navigation_layout_ == nullptr || action == nullptr) {
        return;
    }
    auto* button = new QPushButton(this); // NOLINT(cppcoreguidelines-owning-memory)
    action->setIcon(QIcon::fromTheme(text, action->icon()));
    button->setIcon(action->icon());
    button->setMinimumWidth(kNavigationButtonSide);
    button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    const auto refresh = [button, action]() {
        const auto label = clean_action_text(action->text());
        button->setToolTip(label + QStringLiteral("  ") +
                           action->shortcut().toString(QKeySequence::NativeText));
        button->setAccessibleName(label);
        button->setEnabled(action->isEnabled());
    };
    connect(button, &QPushButton::clicked, action, &QAction::trigger);
    connect(action, &QAction::changed, button, refresh);
    refresh();
    navigation_layout_->addWidget(button);
}

QString GameSidebar::mode_text(PlayMode mode) {
    switch (mode) {
    case PlayMode::HumanVsHuman:
        return GameSidebar::tr("Human vs Human");
    case PlayMode::HumanVsEngine:
        return GameSidebar::tr("Human vs Engine");
    }
    return GameSidebar::tr("Human vs Human");
}

QString GameSidebar::snapshot_detail(const GameSnapshot& snapshot) {
    if (snapshot.terminal) {
        return GameSidebar::tr("Game complete");
    }
    if (snapshot.awaiting_engine_move) {
        return GameSidebar::tr("Engine thinking");
    }
    if (snapshot.engine_to_move) {
        return GameSidebar::tr("Engine to move");
    }
    return mode_text(snapshot.play_mode);
}
