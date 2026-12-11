#include "new_game_dialog.hpp"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFormLayout>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QSvgRenderer>
#include <QVBoxLayout>

#include <algorithm>

namespace {

constexpr int kMaximumMinutes = 24 * 60;
constexpr int kMaximumIncrementSeconds = 60 * 60;
constexpr int kDialogMinimumWidth = 420;
constexpr int kBlitzMinutes = 5;
constexpr int kRapidMinutes = 10;
constexpr int kIncrementalMinutes = 15;
constexpr int kIncrementalSeconds = 10;

[[nodiscard]] QString preset_for(const TimeControl& control) {
    if (!control.enabled) {
        return QStringLiteral("untimed");
    }
    if (control.initial == std::chrono::minutes{kBlitzMinutes} && control.increment.count() == 0) {
        return QStringLiteral("5+0");
    }
    if (control.initial == std::chrono::minutes{kRapidMinutes} && control.increment.count() == 0) {
        return QStringLiteral("10+0");
    }
    if (control.initial == std::chrono::minutes{kIncrementalMinutes} &&
        control.increment == std::chrono::seconds{kIncrementalSeconds}) {
        return QStringLiteral("15+10");
    }
    return QStringLiteral("custom");
}

} // namespace

// QObject parents own controls; constructing the form in order keeps labels and fields paired.
// NOLINTBEGIN(cppcoreguidelines-owning-memory, cppcoreguidelines-prefer-member-initializer)
NewGameDialog::NewGameDialog(NewGameConfig config, QWidget* parent) : QDialog(parent) {
    setWindowTitle(tr("New Game"));
    setModal(true);
    setMinimumWidth(kDialogMinimumWidth);

    auto* root = new QVBoxLayout(this);
    auto* form = new QFormLayout();
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setVerticalSpacing(12);
    root->setSpacing(16);

    mode_combo_ = new QComboBox(this);
    mode_combo_->setObjectName(QStringLiteral("modeCombo"));
    mode_combo_->addItem(tr("Human vs Human"), static_cast<int>(GameMode::HumanVsHuman));
    mode_combo_->addItem(tr("Human vs Engine"), static_cast<int>(GameMode::HumanVsEngine));
    mode_combo_->setCurrentIndex(mode_combo_->findData(static_cast<int>(config.mode)));
    form->addRow(tr("Mode"), mode_combo_);

    color_combo_ = new QComboBox(this);
    color_combo_->setObjectName(QStringLiteral("colorCombo"));
    color_combo_->addItem(tr("White"), static_cast<int>(HumanColorChoice::White));
    color_combo_->addItem(tr("Black"), static_cast<int>(HumanColorChoice::Black));
    color_combo_->addItem(tr("Random"), static_cast<int>(HumanColorChoice::Random));
    color_combo_->setIconSize(QSize{20, 20});
    const auto king_icon = [this](const QString& name) {
        QSvgRenderer renderer(name);
        const int pixels = qCeil(20 * devicePixelRatioF());
        QPixmap icon(pixels, pixels);
        icon.fill(Qt::transparent);
        QPainter painter(&icon);
        renderer.render(&painter);
        painter.end();
        icon.setDevicePixelRatio(devicePixelRatioF());
        return QIcon(icon);
    };
    color_combo_->setItemIcon(0, king_icon(QStringLiteral(":/pieces/white_king.svg")));
    color_combo_->setItemIcon(1, king_icon(QStringLiteral(":/pieces/black_king.svg")));
    color_combo_->setItemIcon(2, QIcon::fromTheme(QStringLiteral("shuffle")));
    color_combo_->setCurrentIndex(color_combo_->findData(static_cast<int>(config.human_color)));
    form->addRow(tr("Human color"), color_combo_);

    time_preset_combo_ = new QComboBox(this);
    time_preset_combo_->setObjectName(QStringLiteral("timePresetCombo"));
    time_preset_combo_->addItem(tr("No clock"), QStringLiteral("untimed"));
    time_preset_combo_->addItem(QStringLiteral("5+0"), QStringLiteral("5+0"));
    time_preset_combo_->addItem(QStringLiteral("10+0"), QStringLiteral("10+0"));
    time_preset_combo_->addItem(QStringLiteral("15+10"), QStringLiteral("15+10"));
    time_preset_combo_->addItem(tr("Custom"), QStringLiteral("custom"));
    time_preset_combo_->setCurrentIndex(
        time_preset_combo_->findData(preset_for(config.time_control)));
    form->addRow(tr("Time control"), time_preset_combo_);

    minutes_spin_ = new QSpinBox(this);
    minutes_spin_->setObjectName(QStringLiteral("minutesSpin"));
    minutes_spin_->setRange(1, kMaximumMinutes);
    minutes_spin_->setSuffix(tr(" min"));
    minutes_spin_->setValue(
        std::max(1, static_cast<int>(std::chrono::duration_cast<std::chrono::minutes>(
                                         config.time_control.initial)
                                         .count())));
    form->addRow(tr("Initial time"), minutes_spin_);

    increment_spin_ = new QSpinBox(this);
    increment_spin_->setObjectName(QStringLiteral("incrementSpin"));
    increment_spin_->setRange(0, kMaximumIncrementSeconds);
    increment_spin_->setSuffix(tr(" s"));
    increment_spin_->setValue(static_cast<int>(
        std::chrono::duration_cast<std::chrono::seconds>(config.time_control.increment).count()));
    form->addRow(tr("Increment"), increment_spin_);
    root->addLayout(form);

    auto* note =
        new QLabel(tr("With no clock, the engine uses the move time set in Preferences."), this);
    note->setObjectName(QStringLiteral("clockNote"));
    note->setWordWrap(true);
    note->setTextInteractionFlags(Qt::TextSelectableByMouse);
    root->addWidget(note);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Play"));
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    root->addWidget(buttons);

    connect(time_preset_combo_, &QComboBox::currentIndexChanged, this,
            [this]() { update_time_controls(); });
    update_time_controls();
    connect(mode_combo_, &QComboBox::currentIndexChanged, this,
            &NewGameDialog::update_time_controls);
}
// NOLINTEND(cppcoreguidelines-owning-memory, cppcoreguidelines-prefer-member-initializer)

NewGameConfig NewGameDialog::config() const {
    const QString preset = time_preset_combo_->currentData().toString();
    return NewGameConfig{
        .mode = static_cast<GameMode>(mode_combo_->currentData().toInt()),
        .human_color = static_cast<HumanColorChoice>(color_combo_->currentData().toInt()),
        .time_control = TimeControl{.enabled = preset != QStringLiteral("untimed"),
                                    .initial = std::chrono::minutes{minutes_spin_->value()},
                                    .increment = std::chrono::seconds{increment_spin_->value()}},
    };
}

void NewGameDialog::changeEvent(QEvent* event) {
    QDialog::changeEvent(event);
    if (event->type() != QEvent::LanguageChange || mode_combo_ == nullptr) {
        return;
    }
    setWindowTitle(tr("New Game"));
    findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->setText(tr("Play"));
    mode_combo_->setItemText(0, tr("Human vs Human"));
    mode_combo_->setItemText(1, tr("Human vs Engine"));
    color_combo_->setItemText(0, tr("White"));
    color_combo_->setItemText(1, tr("Black"));
    color_combo_->setItemText(2, tr("Random"));
    time_preset_combo_->setItemText(0, tr("No clock"));
    time_preset_combo_->setItemText(4, tr("Custom"));
    const auto* form = findChild<QFormLayout*>();
    const auto label = [form](QWidget* field, const QString& text) {
        if (auto* item = qobject_cast<QLabel*>(form->labelForField(field)); item != nullptr) {
            item->setText(text);
        }
    };
    label(mode_combo_, tr("Mode"));
    label(color_combo_, tr("Human color"));
    label(time_preset_combo_, tr("Time control"));
    label(minutes_spin_, tr("Initial time"));
    label(increment_spin_, tr("Increment"));
    minutes_spin_->setSuffix(tr(" min"));
    increment_spin_->setSuffix(tr(" s"));
    findChild<QLabel*>(QStringLiteral("clockNote"))
        ->setText(tr("With no clock, the engine uses the move time set in Preferences."));
}

void NewGameDialog::update_time_controls() {
    const QString preset = time_preset_combo_->currentData().toString();
    const bool custom = preset == QStringLiteral("custom");
    const bool enabled = preset != QStringLiteral("untimed");
    if (preset == QStringLiteral("5+0")) {
        minutes_spin_->setValue(kBlitzMinutes);
        increment_spin_->setValue(0);
    } else if (preset == QStringLiteral("10+0")) {
        minutes_spin_->setValue(kRapidMinutes);
        increment_spin_->setValue(0);
    } else if (preset == QStringLiteral("15+10")) {
        minutes_spin_->setValue(kIncrementalMinutes);
        increment_spin_->setValue(kIncrementalSeconds);
    }
    const bool engine =
        mode_combo_->currentData().toInt() == static_cast<int>(GameMode::HumanVsEngine);
    auto* form = findChild<QFormLayout*>();
    color_combo_->setEnabled(engine);
    form->setRowVisible(color_combo_, engine);
    form->setRowVisible(minutes_spin_, custom);
    form->setRowVisible(increment_spin_, custom);
    findChild<QLabel*>(QStringLiteral("clockNote"))->setVisible(engine && !enabled);
    if (isVisible()) {
        adjustSize();
    }
    minutes_spin_->setEnabled(enabled && custom);
    increment_spin_->setEnabled(enabled && custom);
}
