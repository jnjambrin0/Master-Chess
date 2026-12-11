#include "preferences_dialog.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QStyle>
#include <QTabWidget>
#include <QVBoxLayout>

#include <utility>

namespace {

constexpr int kDialogMinimumWidth = 520;

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
[[nodiscard]] QSpinBox* spin_box(int minimum, int maximum, int value, QWidget* parent,
                                 const QString& suffix = {}) {
    auto* spin = new QSpinBox(parent); // NOLINT(cppcoreguidelines-owning-memory)
    spin->setRange(minimum, maximum);
    spin->setValue(value);
    spin->setAccelerated(true);
    if (!suffix.isEmpty()) {
        spin->setSuffix(suffix);
    }
    return spin;
}

[[nodiscard]] QWidget* path_row(QLineEdit* edit, QPushButton* button, QWidget* parent) {
    auto* row = new QWidget(parent);     // NOLINT(cppcoreguidelines-owning-memory)
    auto* layout = new QHBoxLayout(row); // NOLINT(cppcoreguidelines-owning-memory)
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(edit, 1);
    layout->addWidget(button);
    return row;
}

} // namespace

// NOLINTBEGIN(cppcoreguidelines-owning-memory, cppcoreguidelines-prefer-member-initializer)
PreferencesDialog::PreferencesDialog(GuiSettings settings, QWidget* parent)
    : QDialog(parent), settings_{std::move(settings)} {
    setWindowTitle(PreferencesDialog::tr("Preferences"));
    setWindowModality(Qt::WindowModal);
    setMinimumWidth(kDialogMinimumWidth);

    auto* root = new QVBoxLayout(this);

    auto* tabs = new QTabWidget(this);
    tabs->setObjectName(QStringLiteral("preferencesTabs"));
    root->addWidget(tabs);
    auto* engine_group = new QWidget(tabs);
    auto* engine_form = new QFormLayout(engine_group);
    engine_path_edit_ = new QLineEdit(settings_.engine_path, engine_group);
    auto* engine_browse = new QPushButton(style()->standardIcon(QStyle::SP_DialogOpenButton),
                                          PreferencesDialog::tr("Browse..."), engine_group);
    connect(engine_browse, &QPushButton::clicked, this, &PreferencesDialog::browse_engine);
    engine_form->addRow(PreferencesDialog::tr("Executable"),
                        path_row(engine_path_edit_, engine_browse, engine_group));
    hash_spin_ = spin_box(GuiSettings::min_hash_mb, GuiSettings::max_hash_mb, settings_.hash_mb,
                          engine_group, PreferencesDialog::tr(" MB"));
    threads_spin_ = spin_box(GuiSettings::min_threads, GuiSettings::max_threads, settings_.threads,
                             engine_group);
    multi_pv_spin_ = spin_box(GuiSettings::min_multi_pv, GuiSettings::max_multi_pv,
                              settings_.multi_pv, engine_group);
    move_overhead_spin_ =
        spin_box(GuiSettings::min_move_overhead_ms, GuiSettings::max_move_overhead_ms,
                 settings_.move_overhead_ms, engine_group, PreferencesDialog::tr(" ms"));
    engine_form->addRow(PreferencesDialog::tr("Hash"), hash_spin_);
    engine_form->addRow(PreferencesDialog::tr("Threads"), threads_spin_);
    engine_form->addRow(PreferencesDialog::tr("MultiPV"), multi_pv_spin_);
    engine_form->addRow(PreferencesDialog::tr("Move Overhead"), move_overhead_spin_);
    engine_move_time_spin_ =
        spin_box(GuiSettings::min_engine_move_time_ms, GuiSettings::max_engine_move_time_ms,
                 settings_.engine_move_time_ms, engine_group, PreferencesDialog::tr(" ms"));
    engine_form->addRow(PreferencesDialog::tr("Engine move time"), engine_move_time_spin_);
    auto* pv_note =
        new QLabel(tr("Multiple lines appear only when the engine provides them."), engine_group);
    pv_note->setWordWrap(true);
    engine_form->addRow(pv_note);
    auto* nnue_group = new QWidget(tabs);
    auto* nnue_form = new QFormLayout(nnue_group);
    use_nnue_check_ = new QCheckBox(PreferencesDialog::tr("Use NNUE"), nnue_group);
    use_nnue_check_->setObjectName(QStringLiteral("useNnueCheck"));
    use_nnue_check_->setChecked(settings_.use_nnue);
    eval_file_edit_ = new QLineEdit(settings_.eval_file, nnue_group);
    eval_file_edit_->setObjectName(QStringLiteral("evalFileEdit"));
    auto* eval_browse = new QPushButton(style()->standardIcon(QStyle::SP_DialogOpenButton),
                                        PreferencesDialog::tr("Browse..."), nnue_group);
    connect(eval_browse, &QPushButton::clicked, this, &PreferencesDialog::browse_eval_file);
    nnue_backend_combo_ = new QComboBox(nnue_group);
    nnue_backend_combo_->setObjectName(QStringLiteral("nnueBackendCombo"));
    for (const auto backend : {GuiSettings::NnueBackend::Scalar, GuiSettings::NnueBackend::Neon,
                               GuiSettings::NnueBackend::Auto}) {
        nnue_backend_combo_->addItem(GuiSettings::nnue_backend_to_string(backend),
                                     static_cast<int>(backend));
    }
    nnue_backend_combo_->setCurrentIndex(
        nnue_backend_combo_->findData(static_cast<int>(settings_.nnue_backend)));
    nnue_form->addRow({}, use_nnue_check_);
    nnue_form->addRow(PreferencesDialog::tr("EvalFile"),
                      path_row(eval_file_edit_, eval_browse, nnue_group));
    nnue_form->addRow(PreferencesDialog::tr("Backend"), nnue_backend_combo_);
    auto* nnue_note = new QLabel(
        tr("NNUE is experimental. Leave it off to use the standard evaluation."), nnue_group);
    nnue_note->setWordWrap(true);
    nnue_form->addRow(nnue_note);

    const auto update_nnue_enabled = [this, eval_browse](bool enabled) {
        eval_file_edit_->setEnabled(enabled);
        eval_browse->setEnabled(enabled);
        nnue_backend_combo_->setEnabled(enabled);
    };
    connect(use_nnue_check_, &QCheckBox::toggled, this, update_nnue_enabled);
    update_nnue_enabled(use_nnue_check_->isChecked());

    auto* appearance_group = new QWidget(tabs);
    auto* appearance_form = new QFormLayout(appearance_group);
    language_combo_ = new QComboBox(appearance_group);
    language_combo_->setObjectName(QStringLiteral("languageCombo"));
    language_combo_->addItem(tr("System"), static_cast<int>(GuiSettings::UiLanguage::System));
    language_combo_->addItem(QStringLiteral("English"),
                             static_cast<int>(GuiSettings::UiLanguage::English));
    language_combo_->addItem(QStringLiteral("Español"),
                             static_cast<int>(GuiSettings::UiLanguage::Spanish));
    language_combo_->setCurrentIndex(
        language_combo_->findData(static_cast<int>(settings_.ui_language)));
    appearance_form->addRow(tr("Language"), language_combo_);

    motion_combo_ = new QComboBox(appearance_group);
    motion_combo_->setObjectName(QStringLiteral("motionCombo"));
    motion_combo_->addItem(tr("Follow system"),
                           static_cast<int>(GuiSettings::MotionPreference::System));
    motion_combo_->addItem(tr("Off"), static_cast<int>(GuiSettings::MotionPreference::Off));
    motion_combo_->setCurrentIndex(motion_combo_->findData(static_cast<int>(settings_.motion)));
    appearance_form->addRow(tr("Interface motion"), motion_combo_);
    for (auto* form : {appearance_form, engine_form, nnue_form}) {
        form->setVerticalSpacing(10);
        form->setContentsMargins(18, 18, 18, 18);
        form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    }
    tabs->addTab(appearance_group, tr("General"));
    tabs->addTab(engine_group, tr("Engine"));
    tabs->addTab(nnue_group, tr("NNUE"));
    engine_path_edit_->setAccessibleName(tr("Executable"));
    eval_file_edit_->setAccessibleName(tr("EvalFile"));

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &PreferencesDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &PreferencesDialog::reject);
    root->addWidget(buttons);
}
// NOLINTEND(cppcoreguidelines-owning-memory, cppcoreguidelines-prefer-member-initializer)

void PreferencesDialog::accept() {
    const GuiSettings proposed = settings_from_widgets();
    const QString error = proposed.validation_error();
    if (!error.isEmpty()) {
        QMessageBox::warning(this, PreferencesDialog::tr("Preferences"), error);
        return;
    }
    settings_ = proposed;
    QDialog::accept();
}

void PreferencesDialog::browse_engine() {
    const QString start_dir = engine_path_edit_->text().isEmpty()
                                  ? QString{}
                                  : QFileInfo{engine_path_edit_->text().trimmed()}.absolutePath();
    const QString path =
        QFileDialog::getOpenFileName(this, PreferencesDialog::tr("Select Engine"), start_dir,
                                     PreferencesDialog::tr("Executables (*)"));
    if (!path.isEmpty()) {
        engine_path_edit_->setText(path);
    }
}

void PreferencesDialog::browse_eval_file() {
    const QString start_dir = eval_file_edit_->text().isEmpty()
                                  ? QString{}
                                  : QFileInfo{eval_file_edit_->text().trimmed()}.absolutePath();
    const QString path =
        QFileDialog::getOpenFileName(this, PreferencesDialog::tr("Select NNUE File"), start_dir,
                                     PreferencesDialog::tr("NNUE Files (*.nnue);;All Files (*)"));
    if (!path.isEmpty()) {
        eval_file_edit_->setText(path);
    }
}

GuiSettings PreferencesDialog::settings_from_widgets() const {
    GuiSettings proposed = settings_;
    proposed.engine_path = engine_path_edit_->text().trimmed();
    proposed.hash_mb = hash_spin_->value();
    proposed.threads = threads_spin_->value();
    proposed.multi_pv = multi_pv_spin_->value();
    proposed.move_overhead_ms = move_overhead_spin_->value();
    proposed.use_nnue = use_nnue_check_->isChecked();
    proposed.eval_file = eval_file_edit_->text().trimmed();
    proposed.nnue_backend =
        static_cast<GuiSettings::NnueBackend>(nnue_backend_combo_->currentData().toInt());
    proposed.engine_move_time_ms = engine_move_time_spin_->value();
    proposed.ui_language =
        static_cast<GuiSettings::UiLanguage>(language_combo_->currentData().toInt());
    proposed.motion =
        static_cast<GuiSettings::MotionPreference>(motion_combo_->currentData().toInt());
    return proposed;
}
