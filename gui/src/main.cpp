#include "app_icon.hpp"
#include "board_accessibility.hpp"
#include "main_window.hpp"

#include <QApplication>
#include <QCoreApplication>
#include <QDebug>
#include <QRegularExpression>
#include <QScreen>
#include <QSettings>
#include <QShortcut>
#include <QStringList>
#include <QStyleHints>
#include <QTabWidget>
#include <QTimer>

namespace {

const QSize kCompactSmokeSize{640, 480};
const QSize kStandardSmokeSize{1040, 720};
const QSize kLargeSmokeSize{1440, 900};

[[nodiscard]] QString option_value(const QStringList& arguments, const QString& option_name) {
    const qsizetype option_index = arguments.indexOf(option_name);
    if (option_index < 0 || option_index + 1 >= arguments.size()) {
        return {};
    }
    return arguments.at(option_index + 1);
}

} // namespace

// This entry point also accepts isolated, non-interactive validation options.
// NOLINTNEXTLINE(readability-function-cognitive-complexity)
int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName(QStringLiteral("LocalChessEngine"));
    QApplication::setOrganizationName(QStringLiteral("LocalChessEngine"));
    QApplication::setApplicationVersion(QStringLiteral("0.3.0"));
    QApplication::setWindowIcon(make_app_icon());
    install_board_accessibility();

    const QStringList arguments = QCoreApplication::arguments();
    const QString settings_dir = option_value(arguments, QStringLiteral("--smoke-settings-dir"));
    if (!settings_dir.isEmpty()) {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings_dir);
        QSettings isolated;
        isolated.setValue(QStringLiteral("engine/threads"), 1);
        isolated.setValue(QStringLiteral("engine/hash_mb"), 4);
    }
    const QString color_scheme = option_value(arguments, QStringLiteral("--smoke-color-scheme"));
    if (color_scheme == QStringLiteral("light") || color_scheme == QStringLiteral("dark")) {
        QGuiApplication::styleHints()->setColorScheme(color_scheme == QStringLiteral("light")
                                                          ? Qt::ColorScheme::Light
                                                          : Qt::ColorScheme::Dark);
    }
    if (const auto language = option_value(arguments, QStringLiteral("--smoke-language"));
        !language.isEmpty()) {
        QSettings settings;
        settings.setValue(QStringLiteral("ui/language"), language);
    }

    MainWindow window;
    const auto size_match = QRegularExpression{QStringLiteral("^(\\d{3,4})x(\\d{3,4})$")}.match(
        option_value(arguments, QStringLiteral("--smoke-size")));
    if (size_match.hasMatch()) {
        window.resize(size_match.captured(1).toInt(), size_match.captured(2).toInt());
        window.move(window.screen()->availableGeometry().topLeft());
    }
    window.show();

    if (arguments.contains(QStringLiteral("--smoke-matrix"))) {
        // Validation-only shortcuts: change this window, never global system preferences.
        const auto add_shortcut = [&window](Qt::Key key, auto callback) {
            // QObject parenting owns this test shortcut.
            // NOLINTNEXTLINE(cppcoreguidelines-owning-memory)
            auto* shortcut = new QShortcut(
                QKeySequence{QKeyCombination{Qt::ControlModifier | Qt::AltModifier, key}}, &window);
            QObject::connect(shortcut, &QShortcut::activated, &window, callback);
        };
        const auto resize_window = [&window](QSize size) {
            window.resize(size);
            window.move(window.screen()->availableGeometry().topLeft());
        };
        add_shortcut(Qt::Key_1, [resize_window]() { resize_window(kCompactSmokeSize); });
        add_shortcut(Qt::Key_2, [resize_window]() { resize_window(kStandardSmokeSize); });
        add_shortcut(Qt::Key_3, [resize_window]() { resize_window(kLargeSmokeSize); });
        add_shortcut(Qt::Key_P,
                     [&window]() { window.findChild<QTabWidget*>()->setCurrentIndex(0); });
        add_shortcut(Qt::Key_A, [&window]() {
            window.findChild<QTabWidget*>()->setCurrentIndex(1);
            window.resume_analysis();
        });
    }

    const bool smoke_exit = arguments.contains(QStringLiteral("--smoke-exit"));
    const bool smoke_analyze = arguments.contains(QStringLiteral("--smoke-analyze"));
    const QString board_snapshot_path = option_value(arguments, QStringLiteral("--board-snapshot"));
    const QString window_snapshot_path =
        option_value(arguments, QStringLiteral("--window-snapshot"));
    constexpr int kSmokeAnalyzeDelayMs = 1200;

    if (smoke_analyze) {
        QTimer::singleShot(0, &window, [&window]() { window.resume_analysis(); });
    }

    if (!board_snapshot_path.isEmpty() || !window_snapshot_path.isEmpty()) {
        const int snapshot_delay = smoke_analyze ? kSmokeAnalyzeDelayMs : 0;
        QTimer::singleShot(snapshot_delay, &window,
                           [&window, board_snapshot_path, window_snapshot_path, smoke_exit]() {
                               if (!board_snapshot_path.isEmpty() &&
                                   !window.save_board_snapshot(board_snapshot_path)) {
                                   qWarning()
                                       << "Failed to save board snapshot:" << board_snapshot_path;
                                   QCoreApplication::exit(2);
                                   return;
                               }
                               if (!window_snapshot_path.isEmpty() &&
                                   !window.save_window_snapshot(window_snapshot_path)) {
                                   qWarning()
                                       << "Failed to save window snapshot:" << window_snapshot_path;
                                   QCoreApplication::exit(3);
                                   return;
                               }
                               if (smoke_exit) {
                                   QCoreApplication::quit();
                               }
                           });
    } else if (smoke_exit) {
        QTimer::singleShot(smoke_analyze ? kSmokeAnalyzeDelayMs : 0, &app, &QApplication::quit);
    }

    return QApplication::exec();
}
