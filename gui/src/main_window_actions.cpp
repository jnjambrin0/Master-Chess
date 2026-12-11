#include "app_icon.hpp"
#include "board_viewport.hpp"
#include "main_window.hpp"

#include <QAction>
#include <QCoreApplication>
#include <QDockWidget>
#include <QEvent>
#include <QMenuBar>
#include <QMessageBox>
#include <QStyle>
#include <QToolBar>
#include <QToolButton>

#include <algorithm>

void MainWindow::create_menus() {
    menuBar()->setNativeMenuBar(true);

    auto* file_menu = menuBar()->addMenu(MainWindow::tr("&File"));
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    open_pgn_action_ = new QAction(style()->standardIcon(QStyle::SP_DialogOpenButton),
                                   MainWindow::tr("&Open PGN..."), this);
    open_pgn_action_->setShortcut(QKeySequence::Open);
    open_pgn_action_->setObjectName(QStringLiteral("openPgnAction"));
    connect(open_pgn_action_, &QAction::triggered, this, [this]() { open_pgn(); });
    file_menu->addAction(open_pgn_action_);

    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    load_fen_action_ = new QAction(MainWindow::tr("Load &FEN..."), this);
    load_fen_action_->setObjectName(QStringLiteral("loadFenAction"));
    connect(load_fen_action_, &QAction::triggered, this, [this]() { load_fen(); });
    file_menu->addAction(load_fen_action_);

    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    save_pgn_action_ = new QAction(style()->standardIcon(QStyle::SP_DialogSaveButton),
                                   MainWindow::tr("&Save PGN"), this);
    save_pgn_action_->setShortcut(QKeySequence::Save);
    save_pgn_action_->setObjectName(QStringLiteral("savePgnAction"));
    connect(save_pgn_action_, &QAction::triggered, this, [this]() { save_pgn(); });
    file_menu->addAction(save_pgn_action_);

    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    save_pgn_as_action_ = new QAction(MainWindow::tr("Save PGN &As..."), this);
    save_pgn_as_action_->setShortcut(QKeySequence::SaveAs);
    save_pgn_as_action_->setObjectName(QStringLiteral("savePgnAsAction"));
    connect(save_pgn_as_action_, &QAction::triggered, this, [this]() { save_pgn_as(); });
    file_menu->addAction(save_pgn_as_action_);
    file_menu->addSeparator();

    // QAction lifetime is owned by this QObject parent.
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    new_game_action_ =
        new QAction(style()->standardIcon(QStyle::SP_FileIcon), MainWindow::tr("&New Game"), this);
    new_game_action_->setObjectName(QStringLiteral("newGameAction"));
    new_game_action_->setShortcut(QKeySequence::New);
    connect(new_game_action_, &QAction::triggered, this, [this]() { new_game(); });
    file_menu->addAction(new_game_action_);
    file_menu->addSeparator();

    auto* quit_action = new QAction(style()->standardIcon(QStyle::SP_DialogCloseButton),
                                    MainWindow::tr("&Quit"), this);
    quit_action->setMenuRole(QAction::QuitRole);
    quit_action->setShortcut(QKeySequence::Quit);
    quit_action->setObjectName(QStringLiteral("quitAction"));
    connect(quit_action, &QAction::triggered, this, &QWidget::close);
    file_menu->addAction(quit_action);

    auto* game_menu = menuBar()->addMenu(MainWindow::tr("&Game"));
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    flip_board_action_ = new QAction(MainWindow::tr("&Flip Board"), this);
    flip_board_action_->setObjectName(QStringLiteral("flipBoardAction"));
    flip_board_action_->setShortcut(QKeySequence{Qt::CTRL | Qt::SHIFT | Qt::Key_R});
    connect(flip_board_action_, &QAction::triggered, this, [this]() { flip_board(); });
    game_menu->addAction(flip_board_action_);

    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    resign_action_ = new QAction(MainWindow::tr("&Resign"), this);
    resign_action_->setObjectName(QStringLiteral("resignAction"));
    connect(resign_action_, &QAction::triggered, this, [this]() { resign_game(); });
    game_menu->addAction(resign_action_);
    game_menu->addSeparator();
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    first_move_action_ = new QAction(style()->standardIcon(QStyle::SP_MediaSkipBackward),
                                     MainWindow::tr("First Move"), this);
    connect(first_move_action_, &QAction::triggered, this, [this]() { navigate_first(); });
    game_menu->addAction(first_move_action_);

    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    previous_move_action_ = new QAction(style()->standardIcon(QStyle::SP_MediaSeekBackward),
                                        MainWindow::tr("Previous Move"), this);
    connect(previous_move_action_, &QAction::triggered, this, [this]() { navigate_previous(); });
    game_menu->addAction(previous_move_action_);

    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    next_move_action_ = new QAction(style()->standardIcon(QStyle::SP_MediaSeekForward),
                                    MainWindow::tr("Next Move"), this);
    connect(next_move_action_, &QAction::triggered, this, [this]() { navigate_next(); });
    game_menu->addAction(next_move_action_);

    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    last_move_action_ = new QAction(style()->standardIcon(QStyle::SP_MediaSkipForward),
                                    MainWindow::tr("Last Move"), this);
    connect(last_move_action_, &QAction::triggered, this, [this]() { navigate_last(); });
    game_menu->addAction(last_move_action_);
    first_move_action_->setShortcut(QKeySequence{Qt::CTRL | Qt::Key_Up});
    last_move_action_->setShortcut(QKeySequence{Qt::CTRL | Qt::Key_Down});
    previous_move_action_->setShortcut(QKeySequence{Qt::CTRL | Qt::Key_Left});
    next_move_action_->setShortcut(QKeySequence{Qt::CTRL | Qt::Key_Right});
    last_move_action_->setObjectName(QStringLiteral("lastMoveAction"));
    first_move_action_->setObjectName(QStringLiteral("firstMoveAction"));
    update_pgn_actions();

    view_menu_ = menuBar()->addMenu(MainWindow::tr("&View"));
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    inspector_action_ = new QAction(MainWindow::tr("Show &Inspector"), this);
    inspector_action_->setObjectName(QStringLiteral("inspectorAction"));
    inspector_action_->setCheckable(true);
    inspector_action_->setChecked(inspector_user_visible_);
    inspector_action_->setShortcut(QKeySequence{Qt::CTRL | Qt::ALT | Qt::Key_I});
    connect(inspector_action_, &QAction::toggled, this, &MainWindow::toggle_inspector);
    view_menu_->addAction(inspector_action_);

    auto* engine_menu = menuBar()->addMenu(MainWindow::tr("&Engine"));
    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    start_engine_action_ = new QAction(style()->standardIcon(QStyle::SP_MediaPlay),
                                       MainWindow::tr("&Start Engine"), this);
    connect(start_engine_action_, &QAction::triggered, this, [this]() { start_engine(); });
    engine_menu->addAction(start_engine_action_);

    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    analysis_toggle_action_ = new QAction(MainWindow::tr("&Pause Analysis"), this);
    analysis_toggle_action_->setShortcut(QKeySequence{Qt::CTRL | Qt::ALT | Qt::Key_A});
    analysis_toggle_action_->setObjectName(QStringLiteral("analysisToggleAction"));
    connect(analysis_toggle_action_, &QAction::triggered, this,
            [this]() { toggle_analysis_pause(); });
    engine_menu->addAction(analysis_toggle_action_);

    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    stop_search_action_ = new QAction(style()->standardIcon(QStyle::SP_MediaStop),
                                      MainWindow::tr("Stop &Search"), this);
    connect(stop_search_action_, &QAction::triggered, this, [this]() { stop_engine_search(); });
    engine_menu->addAction(stop_search_action_);

    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    stop_engine_action_ = new QAction(style()->standardIcon(QStyle::SP_DialogCloseButton),
                                      MainWindow::tr("Stop &Engine"), this);
    connect(stop_engine_action_, &QAction::triggered, this, [this]() { stop_engine(); });
    engine_menu->addAction(stop_engine_action_);

    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    restart_engine_action_ = new QAction(style()->standardIcon(QStyle::SP_BrowserReload),
                                         MainWindow::tr("&Restart Engine"), this);
    restart_engine_action_->setObjectName(QStringLiteral("restartEngineAction"));
    connect(restart_engine_action_, &QAction::triggered, this, [this]() { restart_engine(); });
    engine_menu->addAction(restart_engine_action_);

    // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
    preferences_action_ = new QAction(style()->standardIcon(QStyle::SP_FileDialogDetailedView),
                                      MainWindow::tr("&Preferences..."), this);
    preferences_action_->setShortcut(QKeySequence::Preferences);
    preferences_action_->setMenuRole(QAction::PreferencesRole);
    connect(preferences_action_, &QAction::triggered, this, [this]() { open_preferences(); });
    engine_menu->addAction(preferences_action_);
    update_engine_actions();

    auto* help_menu = menuBar()->addMenu(MainWindow::tr("&Help"));
    auto* about_action = new QAction(style()->standardIcon(QStyle::SP_MessageBoxInformation),
                                     MainWindow::tr("&About"), this);
    connect(about_action, &QAction::triggered, this, [this]() { show_about_dialog(); });
    about_action->setMenuRole(QAction::AboutRole);
    about_action->setObjectName(QStringLiteral("aboutAction"));
    help_menu->addAction(about_action);

    auto* license_action = new QAction(style()->standardIcon(QStyle::SP_FileDialogDetailedView),
                                       MainWindow::tr("&Third-Party Notices"), this);
    connect(license_action, &QAction::triggered, this, [this]() { show_license_dialog(); });
    license_action->setObjectName(QStringLiteral("licenseAction"));
    help_menu->addAction(license_action);
}

void MainWindow::create_toolbar() {
    main_toolbar_ = addToolBar(tr("Main"));
    main_toolbar_->setObjectName(QStringLiteral("mainToolbar"));
    main_toolbar_->setMovable(false);
    main_toolbar_->setFloatable(false);
    main_toolbar_->setToolButtonStyle(Qt::ToolButtonIconOnly);
    constexpr int kIconSide = 19;
    main_toolbar_->setIconSize(QSize{kIconSide, kIconSide});
    auto add = [this](QAction* action, const QString& symbol, QStyle::StandardPixmap fallback,
                      bool label = false) {
        action->setIcon(QIcon::fromTheme(symbol, style()->standardIcon(fallback)));
        main_toolbar_->addAction(action);
        auto* button = qobject_cast<QToolButton*>(main_toolbar_->widgetForAction(action));
        if (button && label) {
            button->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        }
    };
    add(new_game_action_, QStringLiteral("plus.circle"), QStyle::SP_FileIcon, true);
    add(open_pgn_action_, QStringLiteral("folder"), QStyle::SP_DialogOpenButton);
    add(save_pgn_action_, QStringLiteral("square.and.arrow.down"), QStyle::SP_DialogSaveButton);
    add(load_fen_action_, QStringLiteral("doc.on.clipboard"), QStyle::SP_FileDialogContentsView);
    main_toolbar_->addSeparator();
    add(flip_board_action_, QStringLiteral("arrow.triangle.2.circlepath"),
        QStyle::SP_BrowserReload);
    add(analysis_toggle_action_, QStringLiteral("chart.xyaxis.line"), QStyle::SP_MediaPlay, true);
    auto* space = new QWidget(main_toolbar_); // NOLINT(cppcoreguidelines-owning-memory)
    space->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    main_toolbar_->addWidget(space);
    add(inspector_action_, QStringLiteral("sidebar.right"), QStyle::SP_FileDialogDetailedView);
}

void MainWindow::retranslate_ui() {
    if (new_game_action_ == nullptr) {
        return;
    }
    new_game_action_->setText(tr("&New Game"));
    open_pgn_action_->setText(tr("&Open PGN..."));
    save_pgn_action_->setText(tr("&Save PGN"));
    save_pgn_as_action_->setText(tr("Save PGN &As..."));
    load_fen_action_->setText(tr("Load &FEN..."));
    flip_board_action_->setText(tr("&Flip Board"));
    resign_action_->setText(tr("&Resign"));
    inspector_action_->setText(tr("&Inspector"));
    first_move_action_->setText(tr("First Move"));
    previous_move_action_->setText(tr("Previous Move"));
    next_move_action_->setText(tr("Next Move"));
    last_move_action_->setText(tr("Last Move"));
    start_engine_action_->setText(tr("&Start Engine"));
    stop_search_action_->setText(tr("Stop &Search"));
    stop_engine_action_->setText(tr("Stop &Engine"));
    restart_engine_action_->setText(tr("&Restart Engine"));
    preferences_action_->setText(tr("&Preferences..."));
    findChild<QAction*>(QStringLiteral("quitAction"))->setText(tr("&Quit"));
    findChild<QAction*>(QStringLiteral("aboutAction"))->setText(tr("&About"));
    findChild<QAction*>(QStringLiteral("licenseAction"))->setText(tr("&Third-Party Notices"));
    const QStringList menu_titles{tr("&File"), tr("&Game"), tr("&View"), tr("&Engine"),
                                  tr("&Help")};
    const auto menus = menuBar()->actions();
    for (qsizetype index = 0; index < std::min(menus.size(), menu_titles.size()); ++index) {
        menus[index]->setText(menu_titles[index]);
    }
    if (inspector_dock_ != nullptr) {
        inspector_dock_->setWindowTitle(tr("Inspector"));
    }
    if (main_toolbar_ != nullptr) {
        main_toolbar_->setWindowTitle(tr("Main"));
    }
    update_engine_actions();
}

void MainWindow::changeEvent(QEvent* event) {
    QMainWindow::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        retranslate_ui();
        if (board_area_ != nullptr) {
            board_area_->setAccessibleName(tr("Board area"));
            centralWidget()->setAccessibleName(tr("Main content"));
        }
        sync_board_from_game();
    }
}

void MainWindow::show_about_dialog() {
    constexpr int kAboutIconPx = 128;
    QMessageBox dialog(this);
    dialog.setWindowTitle(MainWindow::tr("About LocalChessEngine"));
    dialog.setTextFormat(Qt::PlainText);
    dialog.setIconPixmap(render_app_icon_pixmap(kAboutIconPx, devicePixelRatioF()));
    dialog.setText(
        MainWindow::tr("LocalChessEngine %1").arg(QCoreApplication::applicationVersion()));
    dialog.setInformativeText(MainWindow::tr(
        "Local-first chess engine and Qt Widgets desktop shell for macOS on Apple Silicon.\n\n"
        "The UCI engine remains available as a separate command-line executable."));
    dialog.setStandardButtons(QMessageBox::Ok);
    dialog.exec();
}

void MainWindow::show_license_dialog() {
    QMessageBox::information(
        this, MainWindow::tr("Third-Party Notices"),
        MainWindow::tr(
            "Qt 6 Core, Gui, Widgets and Svg are dynamically linked under the Qt "
            "LGPLv3/commercial licensing model.\n\n"
            "Project code, self-authored SVG chess pieces and translations are licensed under "
            "MIT.\n\n"
            "Release bundles include full notices, license texts, Qt relink instructions, and "
            "corresponding source materials under Contents/Resources/Legal."));
}
