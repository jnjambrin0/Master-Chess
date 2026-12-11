#include "main_window.hpp"

#include "board_widget.hpp"
#include "pgn.hpp"

#include <QAction>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QStatusBar>
#include <QVBoxLayout>

#include <expected>
#include <utility>

namespace {

struct LoadedGame {
    GameSessionController session;
    bool main_line_only{};
};

QString pgn_error_text(const gui::pgn::Error& error) {
    return MainWindow::tr("%1 (offset %2)")
        .arg(QString::fromStdString(error.message))
        .arg(static_cast<qulonglong>(error.offset));
}

std::expected<LoadedGame, QString> read_game(const QString& path) {
    QFile file{path};
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly)) {
        return std::unexpected(MainWindow::tr("Cannot open PGN: %1").arg(file.errorString()));
    }
    const auto bytes = file.read(static_cast<qint64>(gui::pgn::max_pgn_bytes) + 1);
    if (file.error() != QFileDevice::NoError) {
        return std::unexpected(MainWindow::tr("Cannot open PGN: %1").arg(file.errorString()));
    }
    if (bytes.size() > static_cast<qsizetype>(gui::pgn::max_pgn_bytes) || !file.atEnd()) {
        return std::unexpected(MainWindow::tr("PGN exceeds the supported size limit."));
    }
    const auto parsed = gui::pgn::parse_game(
        std::string_view{bytes.constData(), static_cast<std::size_t>(bytes.size())});
    if (!parsed) {
        return std::unexpected(
            MainWindow::tr("Invalid PGN: %1").arg(pgn_error_text(parsed.error())));
    }
    LoadedGame result;
    result.main_line_only = !parsed->warnings.empty();
    if (!result.session.load_pgn(*parsed, path.toStdString())) {
        return std::unexpected(MainWindow::tr("PGN move list could not be loaded safely."));
    }
    return result;
}

QString write_game(const gui::pgn::Game& game, const QString& path) {
    const auto text = gui::pgn::write_game(game);
    if (!text) {
        return MainWindow::tr("Cannot export PGN: %1").arg(pgn_error_text(text.error()));
    }
    QSaveFile file{path};
    const auto size = static_cast<qint64>(text->size());
    if (!file.open(QIODevice::WriteOnly) || file.write(text->data(), size) != size) {
        return MainWindow::tr("Cannot write PGN: %1").arg(file.errorString());
    }
    if (!file.commit()) {
        return MainWindow::tr("Cannot commit PGN: %1").arg(file.errorString());
    }
    return {};
}

} // namespace

void MainWindow::set_document_busy(bool busy) {
    document_busy_ = busy;
    for (auto* action : {open_pgn_action_, new_game_action_, load_fen_action_, save_pgn_action_,
                         save_pgn_as_action_}) {
        action->setEnabled(!busy);
    }
    if (!busy) {
        statusBar()->showMessage(game_status_text());
    }
}

bool MainWindow::still_current(std::uint64_t revision) {
    if (revision == revision_) {
        return true;
    }
    statusBar()->showMessage(tr("The position changed. Your current game was kept."));
    return false;
}

QString MainWindow::choose_pgn(FileOperation operation, const QString& suggested) {
    if (pgn_picker_) {
        return pgn_picker_(operation, suggested);
    }
    const auto filter = tr("PGN Files (*.pgn);;All Files (*)");
    if (operation == FileOperation::Open) {
        return QFileDialog::getOpenFileName(this, tr("Open PGN"), suggested, filter);
    }
    return QFileDialog::getSaveFileName(this, tr("Save PGN"), suggested, filter);
}

void MainWindow::open_pgn() {
    if (!maybe_save_changes([this]() { open_pgn(); })) {
        return;
    }
    const auto revision = revision_;
    const QString path =
        choose_pgn(FileOperation::Open, pgn_path_.isEmpty() ? QDir::homePath() : pgn_path_);
    if (path.isEmpty() || !still_current(revision)) {
        return;
    }
    set_document_busy(true);
    statusBar()->showMessage(tr("Reading game…"));
    documents_.start([this, path, revision]() {
        auto result = read_game(path);
        QMetaObject::invokeMethod(
            this,
            [this, path, revision, result = std::move(result)]() mutable {
                set_document_busy(false);
                if (!still_current(revision)) {
                    return;
                }
                if (!result) {
                    QMessageBox::warning(this, tr("Open PGN"), result.error());
                    return;
                }
                discard_search_for_document();
                session_ = std::move(result->session);
                pgn_path_ = path;
                if (result->main_line_only) {
                    protected_source_ = QFileInfo(path).canonicalFilePath();
                    saving_copy_ = true;
                }
                board_bottom_color_ = eng::Color::White;
                board_widget_->set_orientation(board_bottom_color_);
                session_.begin_turn(now_provider_());
                sync_board_from_game(
                    result->main_line_only
                        ? tr("Main line only. Save a copy to preserve the original annotations.")
                        : tr("Loaded PGN. %1").arg(game_status_text()));
            },
            Qt::QueuedConnection);
    });
}

void MainWindow::load_fen() {
    if (!maybe_save_changes([this]() { load_fen(); })) {
        return;
    }
    const auto revision = revision_;
    QDialog dialog{this};
    dialog.setObjectName(QStringLiteral("fenDialog"));
    dialog.setWindowTitle(tr("Load FEN"));
    constexpr int kFenDialogWidth = 500;
    dialog.setMinimumWidth(kFenDialogWidth);
    QVBoxLayout layout{&dialog};
    QLabel label{tr("Forsyth-Edwards Notation")};
    QLineEdit input;
    input.setObjectName(QStringLiteral("fenInput"));
    input.setClearButtonEnabled(true);
    label.setBuddy(&input);
    QLabel error;
    error.setObjectName(QStringLiteral("fenError"));
    error.setWordWrap(true);
    error.setTextFormat(Qt::PlainText);
    QDialogButtonBox buttons{QDialogButtonBox::Ok | QDialogButtonBox::Cancel};
    auto* load = buttons.button(QDialogButtonBox::Ok);
    load->setText(tr("Load"));
    load->setDefault(true);
    layout.addWidget(&label);
    layout.addWidget(&input);
    layout.addWidget(&error);
    layout.addWidget(&buttons);
    std::optional<eng::Position> position;
    connect(&input, &QLineEdit::textChanged, &dialog, [&](const QString& text) {
        const auto parsed = eng::Position::from_fen(text.trimmed().toStdString());
        position.reset();
        if (parsed) {
            position = *parsed;
        }
        load->setEnabled(parsed.has_value());
        error.setText(
            parsed ? QString{}
                   : tr("Invalid FEN: %1").arg(QString::fromStdString(parsed.error().message)));
        input.setAccessibleDescription(error.text());
    });
    input.setText(QString::fromStdString(session_.game().position().to_fen()));
    input.selectAll();
    connect(&buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(&buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted || !position || !still_current(revision)) {
        return;
    }
    discard_search_for_document();
    session_.load_position(*position);
    session_.begin_turn(now_provider_());
    pgn_path_.clear();
    board_bottom_color_ = eng::Color::White;
    board_widget_->set_orientation(board_bottom_color_);
    sync_board_from_game(tr("Position loaded from FEN. %1").arg(game_status_text()));
}

bool MainWindow::maybe_save_changes(Continuation after) {
    if (document_busy_) {
        statusBar()->showMessage(tr("Please wait for the PGN operation to finish."));
        return false;
    }
    if (!session_.is_modified()) {
        return true;
    }
    const auto revision = revision_;
    QMessageBox prompt{QMessageBox::Warning, tr("Unsaved Game"),
                       tr("Do you want to save the current game before continuing?"),
                       QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this};
    prompt.setDefaultButton(QMessageBox::Save);
    const auto choice = static_cast<QMessageBox::StandardButton>(prompt.exec());
    if (choice == QMessageBox::Save) {
        save_pgn(std::move(after));
        return false;
    }
    return choice == QMessageBox::Discard && still_current(revision);
}

void MainWindow::save_pgn(Continuation after) {
    if (pgn_path_.isEmpty() || saving_copy_) {
        save_pgn_as(std::move(after));
        return;
    }
    save_pgn_to_path(pgn_path_, std::move(after));
}

void MainWindow::save_pgn_as(Continuation after) {
    QString suggested = pgn_path_.isEmpty() ? QDir::homePath() : pgn_path_;
    if (saving_copy_) {
        const QFileInfo original{suggested};
        suggested = original.dir().filePath(original.completeBaseName() + tr("-main-line.pgn"));
    }
    QString path = choose_pgn(FileOperation::Save, suggested);
    if (path.isEmpty()) {
        return;
    }
    if (QFileInfo(path).suffix().isEmpty()) {
        path.append(QStringLiteral(".pgn"));
        if (QFileInfo::exists(path) &&
            QMessageBox::question(
                this, tr("Save PGN"), tr("Replace %1?").arg(QFileInfo(path).fileName()),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) {
            return;
        }
    }
    save_pgn_to_path(path, std::move(after));
}

void MainWindow::save_pgn_to_path(const QString& path, Continuation after) {
    if (!protected_source_.isEmpty() && QFileInfo(path).canonicalFilePath() == protected_source_) {
        QMessageBox::warning(this, tr("Save PGN"),
                             tr("Choose a different file to keep the original annotations."));
        return;
    }
    set_document_busy(true);
    statusBar()->showMessage(tr("Saving game…"));
    documents_.start(
        [this, path, revision = revision_, game = session_.game(), after = std::move(after)]() {
            const auto error = write_game(game.to_pgn_game(), path);
            QMetaObject::invokeMethod(
                this,
                [this, path, revision, error, after]() {
                    set_document_busy(false);
                    if (!error.isEmpty()) {
                        QMessageBox::warning(this, tr("Save PGN"), error);
                        return;
                    }
                    if (!still_current(revision)) {
                        return;
                    }
                    pgn_path_ = path;
                    session_.mark_saved(path.toStdString());
                    saving_copy_ = false;
                    sync_board_from_game(tr("Saved PGN. %1").arg(game_status_text()));
                    if (after) {
                        after();
                    }
                },
                Qt::QueuedConnection);
        });
}
