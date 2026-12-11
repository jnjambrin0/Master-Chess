#include <eng/uci.hpp>

#include "board_accessibility.hpp"
#include "board_viewport.hpp"
#include "board_widget.hpp"
#include "engine_info_panel.hpp"
#include "evaluation_bar_widget.hpp"
#include "game_sidebar.hpp"
#include "game_state.hpp"
#include "main_window.hpp"
#include "move_list_model.hpp"
#include "new_game_dialog.hpp"
#include "preferences_dialog.hpp"
#include "translation_manager.hpp"

#include <QAccessible>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStatusBar>
#include <QStyle>
#include <QStyleHints>
#include <QTabWidget>
#include <QTableView>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QtTest/QAbstractItemModelTester>
#include <QtTest/QTest>

// Qt invokes non-static slots; assertion macros add branches and guard optional values.
// Numeric values are explicit input fixtures (sizes, moves and durations).
// NOLINTBEGIN(readability-convert-member-functions-to-static,
// readability-function-cognitive-complexity, cppcoreguidelines-avoid-magic-numbers,
// bugprone-unchecked-optional-access, readability-identifier-length)
class GuiWidgetTest final : public QObject {
    Q_OBJECT

  private slots:
    void initTestCase();
    void board_keyboard_navigation_follows_orientation();
    void board_viewport_keeps_evaluation_adjacent();
    void board_accessibility_exposes_sixty_four_cells();
    void board_move_animation_honors_motion_preference();
    void board_refresh_preserves_drag_and_keyboard_focus();
    void board_coordinates_keep_contrast_above_last_move_overlay();
    void move_list_model_exposes_san_and_ply_mapping();
    void main_window_collapses_inspector_without_clipping_board();
    void main_window_restores_inspector_user_preference_after_compact_close();
    void game_sidebar_exposes_navigable_san_table();
    void new_game_dialog_returns_presets_and_custom_clock();
    void preferences_exposes_appearance_and_disables_nnue_fields();
    void application_language_switches_without_restart();
    void main_window_new_game_configuration_data();
    void main_window_new_game_configuration();
    void main_window_fen_and_unsaved_changes_are_transactional();
    void main_window_analysis_to_engine_move_discards_residual_result();
    void main_window_engine_failure_pauses_clock_and_restart_preserves_game();
    void main_window_save_cancel_close_and_pgn_round_trip();
    void main_window_resignation_requires_confirmation();
    void main_window_annotation_protection_and_racing_save();
    void main_window_promotion_and_cancel();
    void main_window_stale_import_keeps_new_moves();
    void main_window_visual_states();
    void main_window_engine_quits_asynchronously();
    void main_window_timeout_uses_injected_monotonic_time_data();
    void main_window_timeout_uses_injected_monotonic_time();
    void evaluation_accessibility_exposes_read_only_value();
    void san_accessibility_survives_model_updates();

    // End the Qt slots section: moc must not interpret fields as slots.
  private: // NOLINT(readability-redundant-access-specifiers)
    QTemporaryDir settings_directory_;
};

void GuiWidgetTest::initTestCase() {
    QVERIFY(settings_directory_.isValid());
    QCoreApplication::setOrganizationName(QStringLiteral("LocalChessEngineTests"));
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings_directory_.path());
    QVERIFY(QSettings{}.fileName().startsWith(settings_directory_.path()));
    QVERIFY(GuiSettings::defaults(QStringLiteral("/missing/test-engine")).save());
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    install_board_accessibility();
    QAccessible::setActive(true);
}

void GuiWidgetTest::main_window_new_game_configuration_data() {
    QTest::addColumn<int>("mode");
    QTest::addColumn<int>("color");
    QTest::addColumn<QString>("preset");
    for (const auto mode : {GameMode::HumanVsHuman, GameMode::HumanVsEngine}) {
        for (const auto color :
             {HumanColorChoice::White, HumanColorChoice::Black, HumanColorChoice::Random}) {
            const auto name = QStringLiteral("mode%1-color%2")
                                  .arg(static_cast<int>(mode))
                                  .arg(static_cast<int>(color))
                                  .toLatin1();
            QTest::newRow(name.constData())
                << static_cast<int>(mode) << static_cast<int>(color) << QStringLiteral("untimed");
        }
    }
    for (const auto* preset : {"5+0", "10+0", "15+10", "custom"}) {
        QTest::newRow(preset) << static_cast<int>(GameMode::HumanVsHuman)
                              << static_cast<int>(HumanColorChoice::White)
                              << QString::fromLatin1(preset);
    }
}

void GuiWidgetTest::main_window_new_game_configuration() {
    QFETCH(int, mode);
    QFETCH(int, color);
    QFETCH(QString, preset);
    const auto engine =
        QCoreApplication::applicationDirPath() + QStringLiteral("/../engine/localchessengine");
    GuiSettings settings = GuiSettings::defaults(engine);
    settings.threads = 1;
    settings.engine_move_time_ms = 50;
    settings.ui_language = GuiSettings::UiLanguage::English;
    MainWindow window{settings};
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTimer::singleShot(0, &window, [&]() {
        auto* dialog = window.findChild<NewGameDialog*>();
        QVERIFY(dialog != nullptr);
        auto* modes = dialog->findChild<QComboBox*>(QStringLiteral("modeCombo"));
        auto* colors = dialog->findChild<QComboBox*>(QStringLiteral("colorCombo"));
        auto* presets = dialog->findChild<QComboBox*>(QStringLiteral("timePresetCombo"));
        modes->setCurrentIndex(modes->findData(mode));
        colors->setCurrentIndex(colors->findData(color));
        presets->setCurrentIndex(presets->findData(preset));
        if (preset == QStringLiteral("custom")) {
            dialog->findChild<QSpinBox*>(QStringLiteral("minutesSpin"))->setValue(3);
            dialog->findChild<QSpinBox*>(QStringLiteral("incrementSpin"))->setValue(2);
        }
        dialog->accept();
    });
    window.findChild<QAction*>(QStringLiteral("newGameAction"))->trigger();
    QCOMPARE(static_cast<int>(window.session().config().mode), mode);
    QCOMPARE(static_cast<int>(window.session().config().human_color), color);
    QCOMPARE(window.session().config().time_control.enabled, preset != QStringLiteral("untimed"));
    if (mode == static_cast<int>(GameMode::HumanVsEngine) &&
        window.session().human_color() == eng::Color::Black) {
        auto* engine_controller = window.findChild<EngineController*>();
        QTRY_VERIFY_WITH_TIMEOUT(window.session().game().move_count() == 1U ||
                                     engine_controller->state() == EngineController::State::Failed,
                                 90000);
        QVERIFY2(engine_controller->state() != EngineController::State::Failed,
                 qPrintable(window.findChild<QPlainTextEdit*>()->toPlainText()));
        QCOMPARE(window.session().game().move_count(), std::size_t{1});
        QVERIFY(!window.session().is_engine_to_move());
        QCOMPARE(window.session().clock().active_color(), eng::Color::Black);
        QVERIFY(window.session().active_search() != SearchPurpose::EngineMove);
        auto* board = window.findChild<BoardWidget*>(QStringLiteral("gameBoard"));
        QCOMPARE(board->accessible_square_at(0).index(), 7);
    }
}

void GuiWidgetTest::main_window_fen_and_unsaved_changes_are_transactional() {
    auto settings = GuiSettings::defaults(QStringLiteral("/missing/test-engine"));
    settings.ui_language = GuiSettings::UiLanguage::English;
    MainWindow window{settings};
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* fen_action = window.findChild<QAction*>(QStringLiteral("loadFenAction"));
    const auto initial_fen = window.session().game().position().to_fen();
    QTimer::singleShot(0, &window, [&]() {
        auto* dialog = window.findChild<QDialog*>(QStringLiteral("fenDialog"));
        QVERIFY(dialog != nullptr);
        auto* input = dialog->findChild<QLineEdit*>();
        input->setText(QStringLiteral("invalid FEN"));
        const bool disabled =
            !dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->isEnabled();
        const bool explained = !input->accessibleDescription().isEmpty();
        dialog->reject();
        QVERIFY(disabled);
        QVERIFY(explained);
    });
    fen_action->trigger();
    QCOMPARE(window.session().game().position().to_fen(), initial_fen);
    QVERIFY(!window.session().is_modified());

    const auto load_fen = [&]() {
        QTimer::singleShot(0, &window, [&]() {
            auto* dialog = window.findChild<QDialog*>(QStringLiteral("fenDialog"));
            QVERIFY(dialog != nullptr);
            dialog->findChild<QLineEdit*>()->setText(
                QStringLiteral("4k3/8/8/8/8/8/8/R3K3 b - - 0 1"));
            dialog->accept();
        });
        fen_action->trigger();
    };
    load_fen();
    QVERIFY(window.session().is_modified());
    QVERIFY(!window.session().config().time_control.enabled);
    QCOMPARE(window.session().config().mode, GameMode::HumanVsHuman);
    const auto loaded_fen = window.session().game().position().to_fen();
    QTimer::singleShot(0, &window, [&]() {
        auto* prompt = window.findChild<QMessageBox*>();
        QVERIFY(prompt != nullptr);
        prompt->done(QMessageBox::Cancel);
    });
    window.findChild<QAction*>(QStringLiteral("newGameAction"))->trigger();
    QCOMPARE(window.session().game().position().to_fen(), loaded_fen);
    QVERIFY(window.session().is_modified());

    QTimer::singleShot(0, &window, [&]() {
        auto* prompt = window.findChild<QMessageBox*>();
        QVERIFY(prompt != nullptr);
        prompt->done(QMessageBox::Discard);
        QTimer::singleShot(0, &window, [&]() {
            auto* dialog = window.findChild<NewGameDialog*>();
            QVERIFY(dialog != nullptr);
            dialog->accept();
        });
    });
    window.findChild<QAction*>(QStringLiteral("newGameAction"))->trigger();
    QCOMPARE(window.session().game().position().to_fen(), initial_fen);
    QVERIFY(!window.session().is_modified());
}

void GuiWidgetTest::main_window_analysis_to_engine_move_discards_residual_result() {
    auto settings = GuiSettings::defaults(QCoreApplication::applicationDirPath() +
                                          QStringLiteral("/../engine/localchessengine"));
    settings.threads = 1;
    settings.engine_move_time_ms = 50;
    settings.new_game.time_control.enabled = false;
    MainWindow window{settings};
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTimer::singleShot(0, &window, [&]() { window.findChild<NewGameDialog*>()->accept(); });
    window.findChild<QAction*>(QStringLiteral("newGameAction"))->trigger();
    window.resume_analysis();
    auto* engine_controller = window.findChild<EngineController*>();
    QTRY_VERIFY_WITH_TIMEOUT(window.session().active_search() == SearchPurpose::Analysis ||
                                 engine_controller->state() == EngineController::State::Failed,
                             90000);
    QVERIFY2(engine_controller->state() != EngineController::State::Failed,
             qPrintable(window.findChild<QPlainTextEdit*>()->toPlainText()));
    QCOMPARE(window.session().active_search(), SearchPurpose::Analysis);
    const auto* bar = window.findChild<EvaluationBarWidget*>();
    QTRY_VERIFY_WITH_TIMEOUT(bar->evaluation().has_value, 5000);
    const auto* pv = window.findChild<QLabel*>(QStringLiteral("principalVariation"));
    QVERIFY(!pv->text().isEmpty());
    QVERIFY(!pv->text().contains(QRegularExpression(QStringLiteral("[a-h][1-8][a-h][1-8]"))));
    auto* board = window.findChild<BoardWidget*>(QStringLiteral("gameBoard"));
    const auto move = eng::move_from_uci(window.session().game().position(), "e2e4");
    QVERIFY(move.has_value());
    board->squareClicked(move->from().index());
    board->squareClicked(move->to().index());
    QVERIFY(!bar->isVisible());
    QVERIFY(!bar->evaluation().has_value);
    QVERIFY(!window.findChild<QAction*>(QStringLiteral("analysisToggleAction"))->isEnabled());
    QTRY_COMPARE_WITH_TIMEOUT(window.session().game().move_count(), std::size_t{2}, 10000);
    QCOMPARE(window.session().game().position().side_to_move(), eng::Color::White);
    QTest::qWait(100);
    QCOMPARE(window.session().game().move_count(), std::size_t{2});
}

void GuiWidgetTest::main_window_engine_failure_pauses_clock_and_restart_preserves_game() {
    using namespace std::chrono_literals;
    auto settings = GuiSettings::defaults(QCoreApplication::applicationDirPath() +
                                          QStringLiteral("/../engine/localchessengine"));
    settings.threads = 1;
    settings.ui_language = GuiSettings::UiLanguage::English;
    settings.new_game.mode = GameMode::HumanVsEngine;
    settings.new_game.human_color = HumanColorChoice::Black;
    settings.new_game.time_control = TimeControl{.enabled = true, .initial = 10min};
    GameClock::TimePoint now{};
    MainWindow window{settings, nullptr, [&now]() { return now; }};
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTimer::singleShot(0, &window, [&]() { window.findChild<NewGameDialog*>()->accept(); });
    window.findChild<QAction*>(QStringLiteral("newGameAction"))->trigger();
    QVERIFY(!window.session().clock().is_running());
    now += 2min;
    QCOMPARE(window.session().clock().remaining(eng::Color::White, now), 10min);

    auto* controller = window.findChild<EngineController*>();
    auto* process = controller->findChild<QProcess*>();
    QVERIFY(process != nullptr);
    QTRY_COMPARE_WITH_TIMEOUT(window.session().active_search(), SearchPurpose::EngineMove, 90000);
    QVERIFY(window.session().clock().is_running());
    const auto fen_before_failure = window.session().game().position().to_fen();
    now += 2s;
    QCOMPARE(window.session().clock().remaining(eng::Color::White, now), 598s);
    process->kill(); // Fault injection only into the test-owned UCI child process.
    QTRY_COMPARE(controller->state(), EngineController::State::Failed);
    QVERIFY(!window.session().clock().is_running());
    QCOMPARE(window.session().active_search(), SearchPurpose::None);
    QCOMPARE(window.session().game().position().to_fen(), fen_before_failure);
    now += 2min;
    QCOMPARE(window.session().clock().remaining(eng::Color::White, now), 598s);

    window.findChild<QAction*>(QStringLiteral("restartEngineAction"))->trigger();
    QTRY_COMPARE_WITH_TIMEOUT(window.session().active_search(), SearchPurpose::EngineMove, 90000);
    QVERIFY(window.session().clock().is_running());
    QCOMPARE(window.session().game().position().to_fen(), fen_before_failure);
    QCOMPARE(window.session().clock().remaining(eng::Color::White, now), 598s);
    QCOMPARE(window.session().config().human_color, HumanColorChoice::Black);
    QCOMPARE(window.session().clock().active_color(), eng::Color::White);
}

void GuiWidgetTest::board_keyboard_navigation_follows_orientation() {
    BoardWidget board;
    board.resize(400, 400);
    board.set_active_side(eng::Color::White);
    board.show();
    QVERIFY(QTest::qWaitForWindowExposed(&board));
    // The test runner is not a foreground app bundle on macOS. Exercise Qt focus
    // deterministically without taking focus away from the user's native app.
    QT_WARNING_PUSH
    QT_WARNING_DISABLE_DEPRECATED
    QApplication::setActiveWindow(&board);
    QT_WARNING_POP
    board.setFocus(Qt::OtherFocusReason);
    QTRY_VERIFY(board.hasFocus());

    const eng::Square e1 =
        eng::Square::from_file_rank(eng::File::from_index(4), eng::Rank::from_index(0));
    const eng::Square f1 =
        eng::Square::from_file_rank(eng::File::from_index(5), eng::Rank::from_index(0));
    QCOMPARE(board.focused_square(), std::optional<eng::Square>{e1});
    QTest::keyClick(&board, Qt::Key_Right);
    QCOMPARE(board.focused_square(), std::optional<eng::Square>{f1});

    QSignalSpy click_spy{&board, &BoardWidget::squareClicked};
    QTest::keyClick(&board, Qt::Key_Space);
    QCOMPARE(click_spy.count(), 1);
    QCOMPARE(click_spy.at(0).at(0).toInt(), f1.index());

    board.set_orientation(eng::Color::Black);
    board.set_active_side(eng::Color::Black);
    const eng::Square e8 =
        eng::Square::from_file_rank(eng::File::from_index(4), eng::Rank::from_index(7));
    const eng::Square d8 =
        eng::Square::from_file_rank(eng::File::from_index(3), eng::Rank::from_index(7));
    QCOMPARE(board.focused_square(), std::optional<eng::Square>{e8});
    QTest::keyClick(&board, Qt::Key_Right);
    QCOMPARE(board.focused_square(), std::optional<eng::Square>{d8});

    QSignalSpy cancel_spy{&board, &BoardWidget::interactionCancelled};
    QTest::keyClick(&board, Qt::Key_Escape);
    QCOMPARE(cancel_spy.count(), 1);
}

void GuiWidgetTest::board_accessibility_exposes_sixty_four_cells() {
    install_board_accessibility();
    BoardWidget board;
    board.resize(400, 400);

    QAccessibleInterface* interface = QAccessible::queryAccessibleInterface(&board);
    QVERIFY(interface != nullptr);
    QCOMPARE(interface->role(), QAccessible::Table);
    QCOMPARE(interface->childCount(), 64);

    QAccessibleInterface* first_cell = interface->child(0);
    QVERIFY(first_cell != nullptr);
    QCOMPARE(first_cell->role(), QAccessible::Cell);
    QVERIFY(first_cell->text(QAccessible::Name).contains(QStringLiteral("a8")));
    QVERIFY(first_cell->actionInterface() != nullptr);
}

void GuiWidgetTest::board_refresh_preserves_drag_and_keyboard_focus() {
    BoardWidget board;
    board.resize(400, 400);
    board.show();
    QVERIFY(QTest::qWaitForWindowExposed(&board));
    board.set_active_side(eng::Color::White);
    QTest::keyClick(&board, Qt::Key_Right);
    const auto focused = board.focused_square();
    board.set_position(eng::Position::startpos());
    board.set_active_side(eng::Color::White);
    QCOMPARE(board.focused_square(), focused);

    connect(&board, &BoardWidget::squareSelected, &board, [&board]() {
        board.set_position(eng::Position::startpos());
        board.set_active_side(eng::Color::White);
    });
    QSignalSpy drag_spy{&board, &BoardWidget::moveGestureCompleted};
    const auto move = eng::move_from_uci(eng::Position::startpos(), "e2e4");
    QVERIFY(move.has_value());
    const BoardGeometry geometry{board.rect(), eng::Color::White};
    const auto from = geometry.square_rect(move->from()).center();
    const auto to = geometry.square_rect(move->to()).center();
    QTest::mousePress(&board, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(&board, to);
    QTest::mouseRelease(&board, Qt::LeftButton, Qt::NoModifier, to);
    QCOMPARE(drag_spy.count(), 1);
    QCOMPARE(drag_spy.at(0).at(0).toInt(), move->from().index());
    QCOMPARE(drag_spy.at(0).at(1).toInt(), move->to().index());
}

void GuiWidgetTest::board_coordinates_keep_contrast_above_last_move_overlay() {
    BoardWidget board;
    board.resize(400, 400);
    auto palette = board.palette();
    palette.setColor(QPalette::Window, Qt::white);
    board.setPalette(palette);
    board.set_motion_enabled(false);
    const auto start = eng::Position::startpos();
    const auto move = eng::move_from_uci(start, "a2a3");
    QVERIFY(move.has_value());
    auto next = start;
    eng::StateInfo state;
    QVERIFY(next.make_move(*move, state));
    board.set_position(next);
    board.set_last_move(move);
    board.show();
    QVERIFY(QTest::qWaitForWindowExposed(&board));
    const auto rendered = board.grab();
    const auto pixels = rendered.toImage();
    const auto dpr = rendered.devicePixelRatio();
    const auto cell = BoardGeometry{board.rect(), eng::Color::White}.square_rect(move->to());
    bool found_black_coordinate = false;
    // Inside the rank glyph, away from either corner marker or the pawn silhouette.
    for (int y = 5; y < 12; ++y) {
        for (int x = 5; x < 10; ++x) {
            const auto ink =
                pixels.pixelColor(qRound((cell.left() + x) * dpr), qRound((cell.top() + y) * dpr));
            found_black_coordinate =
                found_black_coordinate || (ink.red() < 32 && ink.green() < 32 && ink.blue() < 32);
        }
    }
    QVERIFY(found_black_coordinate);
}

void GuiWidgetTest::board_move_animation_honors_motion_preference() {
    const eng::Position start = eng::Position::startpos();
    const auto move = eng::move_from_uci(start, "e2e4");
    QVERIFY(move.has_value());
    eng::Position next = start;
    eng::StateInfo state;
    QVERIFY(next.make_move(*move, state));

    BoardWidget board;
    board.set_motion_enabled(false);
    board.set_position(start);
    board.set_position(next);
    board.set_last_move(move);
    QCOMPARE(board.is_move_animation_running(), false);

    board.set_motion_enabled(true);
    board.set_position(start);
    board.set_position(next);
    board.set_last_move(move);
    const int style_duration =
        board.style()->styleHint(QStyle::SH_Widget_Animation_Duration, nullptr, &board);
    QCOMPARE(board.is_move_animation_running(), style_duration > 0);
}

void GuiWidgetTest::move_list_model_exposes_san_and_ply_mapping() {
    GuiGameState game;
    for (const auto* notation : {"e2e4", "e7e5", "g1f3"}) {
        const auto move = eng::move_from_uci(game.position(), notation);
        QVERIFY(move.has_value());
        QCOMPARE(game.try_move(move->from(), move->to()).kind,
                 GuiGameState::MoveAttemptKind::Applied);
    }

    MoveListModel model;
    QAbstractItemModelTester model_tester{&model,
                                          QAbstractItemModelTester::FailureReportingMode::QtTest};
    model.set_game(game);
    QCOMPARE(model.rowCount(), 2);
    QCOMPARE(model.columnCount(), 3);
    QCOMPARE(model.data(model.index(0, 0)).toString(), QStringLiteral("1."));
    QCOMPARE(model.data(model.index(0, 1)).toString(), QStringLiteral("e4"));
    QCOMPARE(model.data(model.index(0, 2)).toString(), QStringLiteral("e5"));
    QCOMPARE(model.data(model.index(1, 1)).toString(), QStringLiteral("Nf3"));
    QCOMPARE(model.data(model.index(1, 2)).toString(), QString{});
    QCOMPARE(model.ply_for_index(model.index(0, 1)), std::optional<std::size_t>{1U});
    QCOMPARE(model.ply_for_index(model.index(0, 2)), std::optional<std::size_t>{2U});

    model.set_current_ply(2U);
    QCOMPARE(model.data(model.index(0, 2), MoveListModel::CurrentPlyRole).toBool(), true);
    QCOMPARE(model.data(model.index(0, 1), MoveListModel::CurrentPlyRole).toBool(), false);
}

void GuiWidgetTest::board_viewport_keeps_evaluation_adjacent() {
    BoardViewport viewport;
    viewport.show();
    for (const auto size : {QSize{640, 380}, QSize{1040, 620}, QSize{1440, 800}}) {
        viewport.resize(size);
        QCoreApplication::processEvents();
        const auto board_rect = viewport.board()->geometry();
        const auto bar_rect = viewport.evaluation_bar()->geometry();
        QCOMPARE(board_rect.width(), board_rect.height());
        QCOMPARE(bar_rect.height(), board_rect.height());
        QCOMPARE(board_rect.left() - bar_rect.right(), 9);
        QVERIFY(viewport.rect().contains(board_rect));
        QVERIFY(viewport.rect().contains(bar_rect));
    }
}

void GuiWidgetTest::main_window_collapses_inspector_without_clipping_board() {
    GuiSettings settings = GuiSettings::defaults(QStringLiteral("/missing/test-engine"));
    settings.inspector_visible = true;
    settings.window_geometry.clear();
    settings.window_state.clear();
    MainWindow window{settings};
    window.resize(640, 480);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto* dock = window.findChild<QDockWidget*>(QStringLiteral("inspectorDock"));
    auto* board = window.findChild<BoardWidget*>(QStringLiteral("gameBoard"));
    auto* toolbar = window.findChild<QToolBar*>(QStringLiteral("mainToolbar"));
    QVERIFY(dock != nullptr);
    QVERIFY(board != nullptr);
    auto* board_interface = QAccessible::queryAccessibleInterface(board);
    QVERIFY(board_interface != nullptr);
    QCOMPARE(board_interface->role(), QAccessible::Table);
    QCOMPARE(board_interface->childCount(), 64);
    QVERIFY(board_interface->window() != nullptr);
    QVERIFY(toolbar != nullptr);
    for (const auto* name : {"boardTopPlayer", "boardBottomPlayer"}) {
        const auto* label = window.findChild<QLabel*>(QString::fromLatin1(name));
        QVERIFY(label != nullptr);
        QCOMPARE(label->textFormat(), Qt::PlainText);
    }
    QTRY_VERIFY(!dock->isVisible());
    QTRY_VERIFY(board->width() >= 320);
    QTRY_VERIFY(board->height() >= 320);
    auto* inspector = window.findChild<QAction*>(QStringLiteral("inspectorAction"));
    inspector->trigger();
    QTRY_VERIFY(dock->isVisible());
    QCOMPARE(window.size(), QSize(640, 480));
    QVERIFY(board->width() >= 320);
    QVERIFY(!window.findChild<QLabel*>(QStringLiteral("boardBottomPlayer"))->text().isEmpty());
    inspector->trigger();
    QTRY_VERIFY(!dock->isVisible());
    QVERIFY(window.findChild<QAction*>(QStringLiteral("newGameAction")) != nullptr);
    QVERIFY(window.findChild<QAction*>(QStringLiteral("loadFenAction")) != nullptr);
    QVERIFY(window.findChild<QAction*>(QStringLiteral("flipBoardAction")) != nullptr);

    window.resize(1040, 720);
    QTRY_VERIFY(dock->isVisible());
}

void GuiWidgetTest::main_window_restores_inspector_user_preference_after_compact_close() {
    auto settings = GuiSettings::defaults(QStringLiteral("/missing/test-engine"));
    settings.inspector_visible = true;
    settings.window_geometry.clear();
    settings.window_state.clear();
    MainWindow compact{settings};
    compact.resize(640, 480);
    compact.show();
    QVERIFY(QTest::qWaitForWindowExposed(&compact));
    QTRY_VERIFY(!compact.findChild<QDockWidget*>()->isVisible());
    QVERIFY(compact.close());

    const auto restored_settings = GuiSettings::load(settings.engine_path);
    QVERIFY(restored_settings.inspector_visible);
    MainWindow restored{restored_settings};
    restored.resize(1040, 720);
    restored.show();
    QVERIFY(QTest::qWaitForWindowExposed(&restored));
    auto* dock = restored.findChild<QDockWidget*>();
    auto* toggle = restored.findChild<QAction*>(QStringLiteral("inspectorAction"));
    QTRY_VERIFY(dock->isVisible());
    QVERIFY(toggle->isChecked());
    toggle->trigger();
    QTRY_VERIFY(!dock->isVisible());
    QVERIFY(restored.close());

    const auto hidden_settings = GuiSettings::load(settings.engine_path);
    QVERIFY(!hidden_settings.inspector_visible);
    MainWindow manually_hidden{hidden_settings};
    manually_hidden.resize(1040, 720);
    manually_hidden.show();
    QVERIFY(QTest::qWaitForWindowExposed(&manually_hidden));
    QTRY_VERIFY(!manually_hidden.findChild<QDockWidget*>()->isVisible());
    manually_hidden.resize(640, 480);
    manually_hidden.resize(1440, 900);
    QTRY_VERIFY(!manually_hidden.findChild<QDockWidget*>()->isVisible());
}

void GuiWidgetTest::game_sidebar_exposes_navigable_san_table() {
    GuiGameState game;
    for (const auto* notation : {"e2e4", "e7e5", "g1f3"}) {
        const auto move = eng::move_from_uci(game.position(), notation);
        QVERIFY(move.has_value());
        QCOMPARE(game.try_move(move->from(), move->to()).kind,
                 GuiGameState::MoveAttemptKind::Applied);
    }

    GameSidebar sidebar;
    sidebar.resize(340, 620);
    sidebar.set_game_state(game);
    sidebar.show();
    QVERIFY(QTest::qWaitForWindowExposed(&sidebar));

    auto* tabs = sidebar.findChild<QTabWidget*>(QStringLiteral("inspectorTabs"));
    auto* table = sidebar.findChild<QTableView*>(QStringLiteral("moveTable"));
    QVERIFY(tabs != nullptr);
    QCOMPARE(tabs->count(), 2);
    QVERIFY(table != nullptr);
    QCOMPARE(table->model()->rowCount(), 2);
    auto* analysis = sidebar.findChild<EngineInfoPanel*>();
    QVERIFY(analysis != nullptr);
    EngineController::SearchInfo untrusted_info;
    untrusted_info.pv = QStringList{QStringLiteral("<b>e2e4</b>")};
    analysis->record_search_info(untrusted_info, eng::Color::White);
    auto* pv = analysis->findChild<QLabel*>(QStringLiteral("principalVariation"));
    QVERIFY(pv != nullptr);
    QCOMPARE(pv->textFormat(), Qt::PlainText);
    QCOMPARE(pv->text(), QStringLiteral("<b>e2e4</b>"));
    untrusted_info.multipv = 2;
    untrusted_info.pv = QStringList{QStringLiteral("d4")};
    analysis->record_search_info(untrusted_info, eng::Color::White);
    QVERIFY(pv->text().contains(QStringLiteral("<b>e2e4</b>")));
    QVERIFY(pv->text().contains(QStringLiteral("d4")));
    analysis->clear_position();
    QVERIFY(!pv->text().contains(QStringLiteral("d4")));

    QSignalSpy navigation_spy{&sidebar, &GameSidebar::plyNavigationRequested};
    const QModelIndex knight_move = table->model()->index(1, 1);
    QTest::mouseClick(table->viewport(), Qt::LeftButton, Qt::NoModifier,
                      table->visualRect(knight_move).center());
    QCOMPARE(navigation_spy.count(), 1);
    QCOMPARE(navigation_spy.at(0).at(0).toULongLong(), qulonglong{3});
    table->setCurrentIndex(table->model()->index(0, 2));
    QTest::keyClick(table, Qt::Key_Return);
    QCOMPARE(navigation_spy.count(), 2);
    QCOMPARE(navigation_spy.last().first().toULongLong(), qulonglong{2});
}

void GuiWidgetTest::new_game_dialog_returns_presets_and_custom_clock() {
    NewGameDialog dialog{NewGameConfig::defaults()};
    auto* mode = dialog.findChild<QComboBox*>(QStringLiteral("modeCombo"));
    auto* color = dialog.findChild<QComboBox*>(QStringLiteral("colorCombo"));
    auto* preset = dialog.findChild<QComboBox*>(QStringLiteral("timePresetCombo"));
    auto* minutes = dialog.findChild<QSpinBox*>(QStringLiteral("minutesSpin"));
    auto* increment = dialog.findChild<QSpinBox*>(QStringLiteral("incrementSpin"));
    QVERIFY(mode != nullptr);
    QVERIFY(color != nullptr);
    QVERIFY(preset != nullptr);
    QVERIFY(minutes != nullptr);
    QVERIFY(increment != nullptr);
    QCOMPARE(dialog.config(), NewGameConfig::defaults());

    preset->setCurrentIndex(preset->findData(QStringLiteral("custom")));
    minutes->setValue(3);
    increment->setValue(2);
    NewGameConfig custom = dialog.config();
    QCOMPARE(custom.time_control.enabled, true);
    QCOMPARE(custom.time_control.initial, std::chrono::minutes{3});
    QCOMPARE(custom.time_control.increment, std::chrono::seconds{2});

    preset->setCurrentIndex(preset->findData(QStringLiteral("untimed")));
    QCOMPARE(dialog.config().time_control.enabled, false);
}

void GuiWidgetTest::preferences_exposes_appearance_and_disables_nnue_fields() {
    GuiSettings settings = GuiSettings::defaults(QStringLiteral("/usr/bin/true"));
    settings.use_nnue = false;
    PreferencesDialog dialog{settings};
    auto* eval_file = dialog.findChild<QLineEdit*>(QStringLiteral("evalFileEdit"));
    auto* backend = dialog.findChild<QComboBox*>(QStringLiteral("nnueBackendCombo"));
    auto* language = dialog.findChild<QComboBox*>(QStringLiteral("languageCombo"));
    auto* motion = dialog.findChild<QComboBox*>(QStringLiteral("motionCombo"));
    auto* buttons = dialog.findChild<QDialogButtonBox*>();
    QVERIFY(eval_file != nullptr);
    QVERIFY(backend != nullptr);
    QVERIFY(language != nullptr);
    QVERIFY(motion != nullptr);
    QVERIFY(buttons != nullptr);
    QCOMPARE(eval_file->isEnabled(), false);
    QCOMPARE(backend->isEnabled(), false);

    language->setCurrentIndex(
        language->findData(static_cast<int>(GuiSettings::UiLanguage::Spanish)));
    motion->setCurrentIndex(motion->findData(static_cast<int>(GuiSettings::MotionPreference::Off)));
    QTest::mouseClick(buttons->button(QDialogButtonBox::Ok), Qt::LeftButton);
    QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
    QCOMPARE(dialog.settings().ui_language, GuiSettings::UiLanguage::Spanish);
    QCOMPARE(dialog.settings().motion, GuiSettings::MotionPreference::Off);
}

void GuiWidgetTest::application_language_switches_without_restart() {
    auto settings = GuiSettings::defaults(QStringLiteral("/missing/test-engine"));
    settings.ui_language = GuiSettings::UiLanguage::English;
    MainWindow window{settings};
    const auto help_text = [&window](const QString& action_name) {
        QString text;
        QTimer::singleShot(0, &window, [&window, &text]() {
            if (auto* dialog = window.findChild<QMessageBox*>(); dialog != nullptr) {
                text = dialog->text() + dialog->informativeText();
                dialog->accept();
            }
        });
        window.findChild<QAction*>(action_name)->trigger();
        return text;
    };
    QVERIFY(apply_application_language(GuiSettings::UiLanguage::Spanish));
    NewGameDialog spanish{NewGameConfig::defaults()};
    QCOMPARE(spanish.windowTitle(), QStringLiteral("Nueva partida"));
    QCOMPARE(QCoreApplication::translate("QDockWidget", "Close"), QStringLiteral("Cerrar"));
    QVERIFY(help_text(QStringLiteral("aboutAction"))
                .contains(QStringLiteral("Motor de ajedrez local")));
    const auto spanish_notices = help_text(QStringLiteral("licenseAction"));
    QVERIFY(spanish_notices.contains(QStringLiteral("se enlazan dinámicamente")));
    QVERIFY(spanish_notices.contains(QStringLiteral("traducciones")));
    QVERIFY(!spanish_notices.contains(QStringLiteral("SvgWidgets")));

    QVERIFY(apply_application_language(GuiSettings::UiLanguage::English));
    NewGameDialog english{NewGameConfig::defaults()};
    QCOMPARE(english.windowTitle(), QStringLiteral("New Game"));
    QCOMPARE(QCoreApplication::translate("QDockWidget", "Close"), QStringLiteral("Close"));
    QVERIFY(help_text(QStringLiteral("aboutAction"))
                .contains(QStringLiteral("Local-first chess engine")));
    const auto english_notices = help_text(QStringLiteral("licenseAction"));
    QVERIFY(english_notices.contains(QStringLiteral("are dynamically linked")));
    QVERIFY(english_notices.contains(QStringLiteral("translations")));
    QVERIFY(!english_notices.contains(QStringLiteral("SvgWidgets")));
}

namespace {
void play_move(MainWindow& window, const char* uci) {
    const auto move = eng::move_from_uci(window.session().game().position(), uci);
    QVERIFY2(move.has_value(), uci);
    auto* board = window.findChild<BoardWidget*>();
    board->squareClicked(move->from().index());
    board->squareClicked(move->to().index());
}

void capture(QWidget* widget, const QString& name) {
    const auto root = qEnvironmentVariable("LCE_GUI_CAPTURE_DIR");
    if (!root.isEmpty()) {
        QVERIFY(MainWindow::save_widget_snapshot(
            widget, QDir(root).filePath(name + QStringLiteral(".png"))));
        if (qEnvironmentVariableIsSet("LCE_GUI_NATIVE_CAPTURE")) {
            QTest::qWait(350);
        }
    }
}
} // namespace

void GuiWidgetTest::main_window_annotation_protection_and_racing_save() {
    QTemporaryDir documents;
    QVERIFY(documents.isValid());
    const auto source = documents.filePath(QStringLiteral("source.pgn"));
    const auto copy = documents.filePath(QStringLiteral("copy.pgn"));
    const QByteArray original{"[White \"<b>Alice</b>\"]\n[Black \"Someone with a rather long "
                              "name\"]\n\n1. e4 {opening} *\n"};
    QFile file{source};
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(original), original.size());
    file.close();
    QString target = source;
    QString suggestion;
    MainWindow window{GuiSettings::defaults(QStringLiteral("/missing/test-engine")), nullptr,
                      GameClock::Clock::now,
                      [&](MainWindow::FileOperation mode, const QString& suggested) {
                          if (mode == MainWindow::FileOperation::Save) {
                              suggestion = suggested;
                          }
                          return target;
                      }};
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* open = window.findChild<QAction*>(QStringLiteral("openPgnAction"));
    auto* save = window.findChild<QAction*>(QStringLiteral("savePgnAction"));
    open->trigger();
    QTRY_VERIFY(open->isEnabled());
    QCOMPARE(window.session().game().move_count(), std::size_t{1});
    auto* player = window.findChild<QLabel*>(QStringLiteral("boardBottomPlayer"));
    QCOMPARE(player->textFormat(), Qt::PlainText);
    QCOMPARE(player->text(), QStringLiteral("<b>Alice</b>"));
    play_move(window, "e7e5");
    bool protected_source = false;
    QTimer::singleShot(0, &window, [&window, &protected_source]() {
        auto* warning = window.findChild<QMessageBox*>();
        protected_source = warning != nullptr;
        if (warning) {
            warning->accept();
        }
    });
    save->trigger();
    QVERIFY(protected_source);
    QVERIFY(!suggestion.isEmpty());
    QVERIFY(suggestion != source);
    QVERIFY(window.session().is_modified());
    target = copy;
    save->trigger();
    QVERIFY(!save->isEnabled());
    play_move(window, "g1f3");
    QTRY_VERIFY(save->isEnabled());
    QVERIFY(window.session().is_modified());
    QCOMPARE(window.session().game().move_count(), std::size_t{3});
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), original);
    QFile saved{copy};
    QVERIFY(saved.open(QIODevice::ReadOnly));
    const auto snapshot = saved.readAll();
    QVERIFY(snapshot.contains("e4 e5"));
    QVERIFY(!snapshot.contains("Nf3"));
}

void GuiWidgetTest::main_window_stale_import_keeps_new_moves() {
    QTemporaryDir documents;
    QVERIFY(documents.isValid());
    const auto path = documents.filePath(QStringLiteral("other.pgn"));
    QFile file{path};
    QVERIFY(file.open(QIODevice::WriteOnly));
    QVERIFY(file.write("1. d4 d5 *") > 0);
    file.close();
    MainWindow window{GuiSettings::defaults(QStringLiteral("/missing/test-engine")), nullptr,
                      GameClock::Clock::now,
                      [&path](MainWindow::FileOperation, const QString&) { return path; }};
    auto* open = window.findChild<QAction*>(QStringLiteral("openPgnAction"));
    open->trigger();
    QVERIFY(!open->isEnabled());
    play_move(window, "e2e4");
    QTRY_VERIFY(open->isEnabled());
    QVERIFY(window.session().is_modified());
    QCOMPARE(window.session().game().notation().size(), std::size_t{1});
    QCOMPARE(window.session().game().notation().front(), std::string{"e4"});
}

void GuiWidgetTest::main_window_promotion_and_cancel() {
    auto settings = GuiSettings::defaults(QStringLiteral("/missing/test-engine"));
    settings.ui_language = GuiSettings::UiLanguage::English;
    MainWindow window{settings};
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTimer::singleShot(0, &window, [&window]() {
        auto* dialog = window.findChild<QDialog*>(QStringLiteral("fenDialog"));
        QVERIFY(dialog);
        dialog->findChild<QLineEdit*>()->setText(QStringLiteral("4k3/P7/8/8/8/8/8/4K3 w - - 0 1"));
        dialog->accept();
    });
    window.findChild<QAction*>(QStringLiteral("loadFenAction"))->trigger();
    for (bool cancel : {true, false}) {
        QTimer::singleShot(20, &window, [&window, cancel]() {
            auto* dialog = window.findChild<QDialog*>(QStringLiteral("promotionDialog"));
            QVERIFY(dialog);
            const auto choices = dialog->findChildren<QToolButton*>();
            if (cancel) {
                capture(dialog, QStringLiteral("promotion"));
                QTest::keyClick(dialog, Qt::Key_Escape);
                QCOMPARE(choices.size(), 4);
                return;
            }
            for (auto* button : choices) {
                if (button->text() == QStringLiteral("Knight") && !button->icon().isNull()) {
                    button->click();
                    return;
                }
            }
            dialog->reject();
            QFAIL("Knight promotion missing");
        });
        play_move(window, "a7a8n");
        QCOMPARE(window.session().game().move_count(), cancel ? std::size_t{0} : std::size_t{1});
    }
    QCOMPARE(window.session().game().last_move()->promotion_piece(), eng::PieceType::Knight);
}

void GuiWidgetTest::main_window_engine_quits_asynchronously() {
    auto settings = GuiSettings::defaults(QCoreApplication::applicationDirPath() +
                                          QStringLiteral("/../engine/localchessengine"));
    settings.threads = 1;
    settings.hash_mb = 4;
    MainWindow window{settings};
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    window.resume_analysis();
    QTRY_COMPARE_WITH_TIMEOUT(window.session().active_search(), SearchPurpose::Analysis, 15000);
    auto* engine = window.findChild<EngineController*>();
    window.close();
    QTRY_VERIFY_WITH_TIMEOUT(!window.isVisible(), 4000);
    QVERIFY(!engine->is_running());
    QCOMPARE(window.session().game().move_count(), std::size_t{0});
}

void GuiWidgetTest::main_window_visual_states() {
    const auto root = qEnvironmentVariable("LCE_GUI_CAPTURE_DIR");
    const bool spanish = qEnvironmentVariable("LCE_GUI_LANGUAGE") == QStringLiteral("es");
    const bool dark = qEnvironmentVariable("LCE_GUI_APPEARANCE") == QStringLiteral("dark");
    const bool details = qEnvironmentVariableIsSet("LCE_GUI_DETAILS");
    if (!root.isEmpty()) {
        QGuiApplication::styleHints()->setColorScheme(dark ? Qt::ColorScheme::Dark
                                                           : Qt::ColorScheme::Light);
    }
    auto settings = GuiSettings::defaults(QCoreApplication::applicationDirPath() +
                                          QStringLiteral("/../engine/localchessengine"));
    settings.ui_language =
        spanish ? GuiSettings::UiLanguage::Spanish : GuiSettings::UiLanguage::English;
    settings.threads = 1;
    settings.hash_mb = 4;
    settings.motion = GuiSettings::MotionPreference::Off;
    settings.new_game.mode = GameMode::HumanVsHuman;
    settings.new_game.time_control.initial = std::chrono::minutes{5};
    MainWindow window{settings, nullptr, []() { return GameClock::TimePoint{}; }};
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    if (details) {
        NewGameDialog game{NewGameConfig::defaults(), &window};
        game.show();
        QVERIFY(QTest::qWaitForWindowExposed(&game));
        capture(&game, QStringLiteral("new-game"));
        game.reject();
        PreferencesDialog prefs{settings, &window};
        prefs.show();
        QVERIFY(QTest::qWaitForWindowExposed(&prefs));
        capture(&prefs, QStringLiteral("preferences"));
        prefs.findChild<QTabWidget*>()->setCurrentIndex(1);
        QCoreApplication::processEvents();
        capture(&prefs, QStringLiteral("engine-settings"));
        prefs.findChild<QTabWidget*>()->setCurrentIndex(2);
        QCoreApplication::processEvents();
        capture(&prefs, QStringLiteral("nnue"));
        prefs.reject();
    }
    QTimer::singleShot(0, &window, [&window]() { window.findChild<NewGameDialog*>()->accept(); });
    window.findChild<QAction*>(QStringLiteral("newGameAction"))->trigger();
    for (const auto* uci : {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5", "a7a6", "b5a4", "g8f6", "e1g1",
                            "f8e7", "f1e1", "b7b5", "a4b3", "d7d6"}) {
        play_move(window, uci);
    }
    QCOMPARE(window.session().game().move_count(), std::size_t{14});
    auto* board = window.findChild<BoardWidget*>();
    const auto knight = eng::move_from_uci(window.session().game().position(), "f3g5");
    QVERIFY(knight.has_value());
    const BoardGeometry geometry{board->rect()};
    QTest::mouseClick(board, Qt::LeftButton, Qt::NoModifier,
                      geometry.square_rect(knight->from()).center());
    QVERIFY(!window.session().game().legal_destinations().empty());
    for (const auto size : {QSize{640, 480}, QSize{1040, 720}, QSize{1440, 900}}) {
        window.resize(size);
        QCoreApplication::processEvents();
        QCOMPARE(window.size(), size);
        QCOMPARE(board->width(), board->height());
        QCOMPARE(board->width() % 8, 0);
        QVERIFY(board->width() >= 320);
        QVERIFY(!window.findChild<QLabel*>(QStringLiteral("boardBottomPlayer"))->text().isEmpty());
        QVERIFY(!window.findChild<QLabel*>(QStringLiteral("boardTopPlayer"))->text().isEmpty());
        capture(&window, QString::number(size.width()));
        if (details && size.width() == 640) {
            window.findChild<QAction*>(QStringLiteral("inspectorAction"))->trigger();
            QCoreApplication::processEvents();
            capture(&window, QStringLiteral("compact-inspector"));
            window.findChild<QAction*>(QStringLiteral("inspectorAction"))->trigger();
        }
    }
    QVERIFY(!window.findChild<EngineController*>()->is_running());
    if (details) {
        window.resize(1040, 720);
        window.findChild<GameSidebar*>()->plyNavigationRequested(9);
        QCoreApplication::processEvents();
        capture(&window, QStringLiteral("review"));
        window.findChild<QAction*>(QStringLiteral("lastMoveAction"))->trigger();
        window.resume_analysis();
        auto* evaluation = window.findChild<EvaluationBarWidget*>();
        QTRY_VERIFY_WITH_TIMEOUT(evaluation->evaluation().has_value, 5000);
        QTest::qWait(450);
        capture(&window, QStringLiteral("analysis"));
        for (auto size : {QSize{1440, 900}, QSize{640, 480}}) {
            window.resize(size);
            if (size.width() == 640) {
                window.findChild<QAction*>(QStringLiteral("inspectorAction"))->setChecked(true);
            }
            QCoreApplication::processEvents();
            QCOMPARE(window.size(), size);
            QVERIFY(board->width() >= 320);
            QVERIFY(evaluation->isVisible());
            QVERIFY(window.findChild<QDockWidget*>()->isVisible());
            capture(&window, QStringLiteral("analysis-") + QString::number(size.width()));
        }
        window.findChild<QAction*>(QStringLiteral("analysisToggleAction"))->trigger();
        QVERIFY(window.session().analysis_paused());
        window.findChild<QAction*>(QStringLiteral("firstMoveAction"))->trigger();
        QVERIFY(!evaluation->evaluation().has_value);
        QVERIFY(!evaluation->isVisible());
    }
}

void GuiWidgetTest::main_window_save_cancel_close_and_pgn_round_trip() {
    QTemporaryDir documents;
    QVERIFY(documents.isValid());
    auto settings = GuiSettings::defaults(QStringLiteral("/missing/test-engine"));
    settings.ui_language = GuiSettings::UiLanguage::English;
    QString selected_path;
    MainWindow window{
        settings, nullptr, GameClock::Clock::now,
        [&selected_path](MainWindow::FileOperation, const QString&) { return selected_path; }};
    QTimer dialog_watchdog;
    dialog_watchdog.setInterval(5000);
    connect(&dialog_watchdog, &QTimer::timeout, &window, [&]() {
        if (auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget())) {
            const auto title = dialog->windowTitle();
            dialog->reject();
            QFAIL(qPrintable(QStringLiteral("Unexpected modal timeout: %1").arg(title)));
        }
    });
    dialog_watchdog.start();
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* board = window.findChild<BoardWidget*>();
    const auto move = eng::move_from_uci(window.session().game().position(), "e2e4");
    QVERIFY(move.has_value());
    board->squareClicked(move->from().index());
    board->squareClicked(move->to().index());
    QVERIFY(window.session().is_modified());
    QVERIFY(window.isWindowModified());
    QVERIFY(window.session().analysis_paused());
    QVERIFY(!window.findChild<EngineController*>()->is_running());
    QVERIFY(!window.findChild<QTimer*>(QStringLiteral("gameClockTimer"))->isActive());
    window.findChild<QAction*>(QStringLiteral("firstMoveAction"))->trigger();
    QVERIFY(!board->playable());
    QVERIFY(!window.findChild<QAction*>(QStringLiteral("resignAction"))->isEnabled());
    auto* resume = window.findChild<QPushButton*>(QStringLiteral("returnToGame"));
    QVERIFY(resume->isVisible());
    resume->click();
    QVERIFY(board->playable());
    QVERIFY(!resume->isVisible());

    // The empty picker result simulates Cancel. File validation and I/O are real.
    window.findChild<QAction*>(QStringLiteral("savePgnAction"))->trigger();
    QVERIFY(window.session().is_modified());
    const auto prompt_choice = [&window](QMessageBox::StandardButton choice) {
        QTimer::singleShot(0, &window, [&window, choice]() {
            auto* prompt = window.findChild<QMessageBox*>();
            QVERIFY(prompt != nullptr);
            prompt->button(choice)->click();
        });
    };
    prompt_choice(QMessageBox::Cancel);
    QVERIFY(!window.close());
    QVERIFY(window.isVisible());

    const auto path = documents.filePath(QStringLiteral("round-trip.pgn"));
    selected_path = path;
    window.findChild<QAction*>(QStringLiteral("savePgnAction"))->trigger();
    QTRY_VERIFY(!window.session().is_modified());
    QVERIFY(QFileInfo::exists(path));
    QVERIFY(!window.session().is_modified());
    QVERIFY(!window.isWindowModified());
    QCOMPARE(window.session().document_path(), path.toStdString());
    QVERIFY(window.windowTitle().contains(QStringLiteral("round-trip.pgn")));
    const auto saved_fen = window.session().game().position().to_fen();

    window.findChild<QAction*>(QStringLiteral("openPgnAction"))->trigger();
    QTRY_VERIFY(window.findChild<QAction*>(QStringLiteral("openPgnAction"))->isEnabled());
    QCOMPARE(window.session().game().position().to_fen(), saved_fen);
    QCOMPARE(window.session().game().move_count(), std::size_t{1});
    QVERIFY(!window.session().is_modified());

    const auto reply = eng::move_from_uci(window.session().game().position(), "e7e5");
    QVERIFY(reply.has_value());
    board->squareClicked(reply->from().index());
    board->squareClicked(reply->to().index());
    QVERIFY(window.session().is_modified());
    prompt_choice(QMessageBox::Save);
    QVERIFY(!window.close());
    QTRY_VERIFY(!window.isVisible());
    QVERIFY(!window.session().is_modified());
    QFile file{path};
    QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(file.readAll().contains("e4 e5"));
}

void GuiWidgetTest::main_window_resignation_requires_confirmation() {
    auto settings = GuiSettings::defaults(QStringLiteral("/missing/test-engine"));
    settings.ui_language = GuiSettings::UiLanguage::English;
    MainWindow window{settings};
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto* action = window.findChild<QAction*>(QStringLiteral("resignAction"));
    QVERIFY(!action->isEnabled());
    auto* board = window.findChild<BoardWidget*>();
    const auto move = eng::move_from_uci(window.session().game().position(), "e2e4");
    QVERIFY(move.has_value());
    board->squareClicked(move->from().index());
    board->squareClicked(move->to().index());
    QVERIFY(action->isEnabled());
    for (const auto choice : {QMessageBox::Cancel, QMessageBox::Yes}) {
        QTimer::singleShot(0, &window, [&window, choice]() {
            auto* prompt = window.findChild<QMessageBox*>();
            QVERIFY(prompt != nullptr);
            prompt->button(choice)->click();
        });
        action->trigger();
        QCOMPARE(window.session().game().status().terminal, choice == QMessageBox::Yes);
    }
    QCOMPARE(window.session().game().status().kind, GuiGameState::StatusKind::Resignation);
    QCOMPARE(window.session().game().status().winner, eng::Color::White);
    QCOMPARE(window.session().game().to_pgn_game().result, std::string{"1-0"});
    QVERIFY(!window.session().clock().is_running());
    QVERIFY(!action->isEnabled());
}

void GuiWidgetTest::main_window_timeout_uses_injected_monotonic_time_data() {
    QTest::addColumn<int>("scenario");
    QTest::newRow("human-white") << 0;
    QTest::newRow("engine-white") << 1;
    QTest::newRow("engine-black") << 2;
}

void GuiWidgetTest::main_window_timeout_uses_injected_monotonic_time() {
    QFETCH(int, scenario);
    auto now = GameClock::TimePoint{};
    auto settings = GuiSettings::defaults(QCoreApplication::applicationDirPath() +
                                          QStringLiteral("/../engine/localchessengine"));
    settings.threads = 1;
    settings.ui_language = GuiSettings::UiLanguage::English;
    settings.new_game.human_color =
        scenario == 1 ? HumanColorChoice::Black : HumanColorChoice::White;
    settings.new_game.time_control =
        TimeControl{.enabled = true, .initial = std::chrono::minutes{10}};
    MainWindow window{settings, nullptr, [&now]() { return now; }};
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    QTimer::singleShot(0, &window, [&]() { window.findChild<NewGameDialog*>()->accept(); });
    window.findChild<QAction*>(QStringLiteral("newGameAction"))->trigger();
    auto* engine = window.findChild<EngineController*>();
    QTRY_VERIFY_WITH_TIMEOUT(window.session().clock().is_running() ||
                                 engine->state() == EngineController::State::Failed,
                             90000);
    QVERIFY2(engine->state() != EngineController::State::Failed,
             qPrintable(window.findChild<QPlainTextEdit*>()->toPlainText()));
    if (scenario == 2) {
        auto* board = window.findChild<BoardWidget*>();
        const auto move = eng::move_from_uci(window.session().game().position(), "e2e4");
        QVERIFY(move.has_value());
        board->squareClicked(move->from().index());
        board->squareClicked(move->to().index());
    }
    if (scenario != 0) {
        QTRY_COMPARE_WITH_TIMEOUT(window.session().active_search(), SearchPurpose::EngineMove,
                                  90000);
        QVERIFY(window.session().clock().is_running());
    }
    const auto losing_side = scenario == 2 ? eng::Color::Black : eng::Color::White;
    now += std::chrono::minutes{11};
    QTRY_COMPARE(window.session().phase(), SessionPhase::Terminal);
    QCOMPARE(window.session().game().status().kind, GuiGameState::StatusKind::Timeout);
    QCOMPARE(window.session().game().status().winner, eng::opposite(losing_side));
    QCOMPARE(window.session().active_search(), SearchPurpose::None);
    QVERIFY(!window.session().clock().is_running());
    const auto count = window.session().game().move_count();
    QTest::qWait(200);
    QCOMPARE(window.session().game().move_count(), count);
    QVERIFY(window.session().is_modified());
}

void GuiWidgetTest::san_accessibility_survives_model_updates() {
    GameSidebar sidebar;
    GuiGameState game;
    sidebar.set_game_state(game);
    sidebar.show();
    QVERIFY(QTest::qWaitForWindowExposed(&sidebar));
    auto* table = sidebar.findChild<QTableView*>(QStringLiteral("moveTable"));
    auto* accessible = QAccessible::queryAccessibleInterface(table);
    QVERIFY(accessible != nullptr);
#ifdef Q_OS_MACOS
    QCOMPARE(accessible->role(), QAccessible::List);
    QCOMPARE(accessible->childCount(), 0);
#endif
    for (const auto* notation : {"e2e4", "e7e5", "g1f3"}) {
        const auto move = eng::move_from_uci(game.position(), notation);
        QVERIFY(move.has_value());
        QCOMPARE(game.try_move(move->from(), move->to()).kind,
                 GuiGameState::MoveAttemptKind::Applied);
        sidebar.set_game_state(game);
        QCoreApplication::processEvents();
        QVERIFY(QAccessible::queryAccessibleInterface(table) != nullptr);
#ifdef Q_OS_MACOS
        QCOMPARE(accessible->childCount(), static_cast<int>(game.move_count()));
        QVERIFY(accessible->child(accessible->childCount() - 1)->actionInterface() != nullptr);
#endif
    }
#ifdef Q_OS_MACOS
    QSignalSpy navigation{&sidebar, &GameSidebar::plyNavigationRequested};
    accessible->child(0)->actionInterface()->doAction(QAccessibleActionInterface::pressAction());
    QCOMPARE(navigation.count(), 1);
    QCOMPARE(navigation.at(0).at(0).toULongLong(), qulonglong{1});
#endif
}

void GuiWidgetTest::evaluation_accessibility_exposes_read_only_value() {
    EvaluationBarWidget bar;
    auto* accessible = QAccessible::queryAccessibleInterface(&bar);
    QVERIFY(accessible != nullptr);
    QVERIFY(accessible->state().readOnly);
    auto* value = accessible->valueInterface();
    QVERIFY(value != nullptr);
    QCOMPARE(value->minimumValue().toDouble(), 0.0);
    QCOMPARE(value->maximumValue().toDouble(), 100.0);
    QVERIFY(!value->currentValue().isValid());
    bar.set_evaluation(gui::neutral_evaluation_display());
    QCOMPARE(value->currentValue().toDouble(), 50.0);
    value->setCurrentValue(0.0);
    QCOMPARE(value->currentValue().toDouble(), 50.0);

    EngineInfoPanel panel;
    panel.resize(340, 620);
    EngineController::SearchInfo info;
    info.has_score_cp = true;
    panel.record_search_info(info, eng::Color::White);
    panel.record_search_info(info, eng::Color::White);
    panel.show();
    QVERIFY(QTest::qWaitForWindowExposed(&panel));
    auto* graph = panel.findChild<QWidget*>(QStringLiteral("evaluationGraph"));
    QVERIFY(graph != nullptr);
    for (const bool dark : {false, true}) {
        const QColor background = dark ? QColor{Qt::black} : QColor{Qt::white};
        const QColor foreground = dark ? QColor{Qt::white} : QColor{Qt::black};
        auto palette = graph->palette();
        palette.setColor(QPalette::Base, background);
        palette.setColor(QPalette::Text, foreground);
        // A deliberately low-contrast accent must not make the series disappear.
        palette.setColor(QPalette::Highlight, background);
        graph->setPalette(palette);
        const auto rendered = graph->grab();
        const auto pixels = rendered.toImage();
        const auto center = graph->rect().center();
        const auto dpr = rendered.devicePixelRatio();
        bool found_foreground = false;
        for (int offset = -2; offset <= 2; ++offset) {
            found_foreground = found_foreground ||
                               pixels.pixelColor(qRound(center.x() * dpr),
                                                 qRound((center.y() + offset) * dpr)) == foreground;
        }
        QVERIFY(found_foreground);
    }
}

QTEST_MAIN(GuiWidgetTest)

#include "gui_widget_test.moc"
// NOLINTEND(readability-convert-member-functions-to-static,
// readability-function-cognitive-complexity, cppcoreguidelines-avoid-magic-numbers,
// bugprone-unchecked-optional-access, readability-identifier-length)
