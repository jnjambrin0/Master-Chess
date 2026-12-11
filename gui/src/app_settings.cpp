#include "app_settings.hpp"

#include <QCoreApplication>

#include <QFileInfo>
#include <QSettings>
#include <QStringList>

namespace {

constexpr auto* kEnginePathKey = "engine/path";
constexpr auto* kHashMbKey = "engine/hash_mb";
constexpr auto* kThreadsKey = "engine/threads";
constexpr auto* kMultiPvKey = "engine/multi_pv";
constexpr auto* kMoveOverheadMsKey = "engine/move_overhead_ms";
constexpr auto* kUseNnueKey = "engine/use_nnue";
constexpr auto* kEvalFileKey = "engine/eval_file";
constexpr auto* kNnueBackendKey = "engine/nnue_backend";
constexpr auto* kEngineMoveTimeMsKey = "game/engine_move_time_ms";
constexpr auto* kSchemaVersionKey = "settings/schema_version";
constexpr auto* kGameModeKey = "game/mode";
constexpr auto* kHumanColorKey = "game/human_color";
constexpr auto* kTimeEnabledKey = "game/time_enabled";
constexpr auto* kInitialTimeMsKey = "game/initial_time_ms";
constexpr auto* kIncrementMsKey = "game/increment_ms";
constexpr auto* kUiLanguageKey = "ui/language";
constexpr auto* kMotionKey = "ui/motion";
constexpr auto* kInspectorVisibleKey = "ui/inspector_visible";
constexpr auto* kInspectorWidthKey = "ui/inspector_width";
constexpr auto* kWindowGeometryKey = "ui/window_geometry";
constexpr auto* kWindowStateKey = "ui/window_state";
constexpr int kMaxClockMilliseconds = 24 * 60 * 60 * 1000;
constexpr int kMaxIncrementMilliseconds = 60 * 60 * 1000;

[[nodiscard]] QString game_mode_to_string(GameMode mode) {
    return mode == GameMode::HumanVsHuman ? QStringLiteral("human") : QStringLiteral("engine");
}

[[nodiscard]] GameMode game_mode_from_string(const QString& text) {
    return text.trimmed().compare(QStringLiteral("human"), Qt::CaseInsensitive) == 0
               ? GameMode::HumanVsHuman
               : GameMode::HumanVsEngine;
}

[[nodiscard]] QString human_color_to_string(HumanColorChoice color) {
    switch (color) {
    case HumanColorChoice::White:
        return QStringLiteral("white");
    case HumanColorChoice::Black:
        return QStringLiteral("black");
    case HumanColorChoice::Random:
        return QStringLiteral("random");
    }
    return QStringLiteral("white");
}

[[nodiscard]] HumanColorChoice human_color_from_string(const QString& text) {
    const QString normalized = text.trimmed().toLower();
    if (normalized == QStringLiteral("black")) {
        return HumanColorChoice::Black;
    }
    if (normalized == QStringLiteral("random")) {
        return HumanColorChoice::Random;
    }
    return HumanColorChoice::White;
}

[[nodiscard]] bool contains_line_break(const QString& text) {
    return text.contains(QLatin1Char('\n')) || text.contains(QLatin1Char('\r'));
}

// NOLINTNEXTLINE(bugprone-easily-swappable-parameters)
[[nodiscard]] int setting_int(QSettings& settings, const char* key, int fallback, int minimum,
                              int maximum) {
    bool parsed = false;
    const int value = settings.value(QString::fromLatin1(key), fallback).toInt(&parsed);
    if (!parsed || value < minimum || value > maximum) {
        return fallback;
    }
    return value;
}

[[nodiscard]] QString single_line_setting(QSettings& settings, const char* key,
                                          const QString& fallback) {
    QString value = settings.value(QString::fromLatin1(key), fallback).toString().trimmed();
    if (value.isEmpty() || contains_line_break(value)) {
        return fallback;
    }
    return value;
}

[[nodiscard]] QString validate_range(int value, int minimum, int maximum, const QString& label) {
    if (value < minimum || value > maximum) {
        return QCoreApplication::translate("GuiSettings", "%1 must be between %2 and %3.")
            .arg(label)
            .arg(minimum)
            .arg(maximum);
    }
    return {};
}

} // namespace

GuiSettings GuiSettings::defaults(const QString& fallback_engine_path) {
    GuiSettings settings;
    settings.engine_path = fallback_engine_path.trimmed();
    return settings;
}

GuiSettings GuiSettings::load(const QString& fallback_engine_path) {
    QSettings settings;
    return load_from(settings, fallback_engine_path);
}

GuiSettings GuiSettings::load_from(QSettings& settings, const QString& fallback_engine_path) {
    GuiSettings loaded = defaults(fallback_engine_path);
    loaded.engine_path = single_line_setting(settings, kEnginePathKey, loaded.engine_path);
    loaded.hash_mb = setting_int(settings, kHashMbKey, default_hash_mb, min_hash_mb, max_hash_mb);
    loaded.threads = setting_int(settings, kThreadsKey, default_threads, min_threads, max_threads);
    loaded.multi_pv =
        setting_int(settings, kMultiPvKey, default_multi_pv, min_multi_pv, max_multi_pv);
    loaded.move_overhead_ms = setting_int(settings, kMoveOverheadMsKey, default_move_overhead_ms,
                                          min_move_overhead_ms, max_move_overhead_ms);
    loaded.use_nnue = settings.value(QString::fromLatin1(kUseNnueKey), false).toBool();
    loaded.eval_file = single_line_setting(settings, kEvalFileKey, {});
    loaded.nnue_backend =
        nnue_backend_from_string(settings
                                     .value(QString::fromLatin1(kNnueBackendKey),
                                            nnue_backend_to_string(NnueBackend::Scalar))
                                     .toString(),
                                 NnueBackend::Scalar);
    loaded.engine_move_time_ms =
        setting_int(settings, kEngineMoveTimeMsKey, default_engine_move_time_ms,
                    min_engine_move_time_ms, max_engine_move_time_ms);
    const NewGameConfig defaults_config = NewGameConfig::defaults();
    loaded.new_game = NewGameConfig{
        .mode = game_mode_from_string(
            settings
                .value(QString::fromLatin1(kGameModeKey), game_mode_to_string(defaults_config.mode))
                .toString()),
        .human_color =
            human_color_from_string(settings
                                        .value(QString::fromLatin1(kHumanColorKey),
                                               human_color_to_string(defaults_config.human_color))
                                        .toString()),
        .time_control =
            TimeControl{.enabled = settings
                                       .value(QString::fromLatin1(kTimeEnabledKey),
                                              defaults_config.time_control.enabled)
                                       .toBool(),
                        .initial = std::chrono::milliseconds{setting_int(
                            settings, kInitialTimeMsKey,
                            static_cast<int>(defaults_config.time_control.initial.count()), 0,
                            kMaxClockMilliseconds)},
                        .increment = std::chrono::milliseconds{setting_int(
                            settings, kIncrementMsKey,
                            static_cast<int>(defaults_config.time_control.increment.count()), 0,
                            kMaxIncrementMilliseconds)}}};
    if (!loaded.new_game.is_valid()) {
        loaded.new_game = defaults_config;
    }
    loaded.ui_language = ui_language_from_string(
        settings.value(QString::fromLatin1(kUiLanguageKey), QStringLiteral("system")).toString());
    loaded.motion = motion_from_string(
        settings.value(QString::fromLatin1(kMotionKey), QStringLiteral("system")).toString());
    loaded.inspector_visible =
        settings.value(QString::fromLatin1(kInspectorVisibleKey), true).toBool();
    loaded.inspector_width = setting_int(settings, kInspectorWidthKey, default_inspector_width,
                                         min_inspector_width, max_inspector_width);
    loaded.window_geometry = settings.value(QString::fromLatin1(kWindowGeometryKey)).toByteArray();
    loaded.window_state = settings.value(QString::fromLatin1(kWindowStateKey)).toByteArray();
    return loaded;
}

bool GuiSettings::save() const {
    QSettings settings;
    return save_to(settings);
}

bool GuiSettings::save_to(QSettings& settings) const {
    settings.setValue(QString::fromLatin1(kSchemaVersionKey), schema_version);
    settings.setValue(QString::fromLatin1(kEnginePathKey), engine_path.trimmed());
    settings.setValue(QString::fromLatin1(kHashMbKey), hash_mb);
    settings.setValue(QString::fromLatin1(kThreadsKey), threads);
    settings.setValue(QString::fromLatin1(kMultiPvKey), multi_pv);
    settings.setValue(QString::fromLatin1(kMoveOverheadMsKey), move_overhead_ms);
    settings.setValue(QString::fromLatin1(kUseNnueKey), use_nnue);
    settings.setValue(QString::fromLatin1(kEvalFileKey), eval_file.trimmed());
    settings.setValue(QString::fromLatin1(kNnueBackendKey), nnue_backend_to_string(nnue_backend));
    settings.setValue(QString::fromLatin1(kEngineMoveTimeMsKey), engine_move_time_ms);
    settings.setValue(QString::fromLatin1(kGameModeKey), game_mode_to_string(new_game.mode));
    settings.setValue(QString::fromLatin1(kHumanColorKey),
                      human_color_to_string(new_game.human_color));
    settings.setValue(QString::fromLatin1(kTimeEnabledKey), new_game.time_control.enabled);
    settings.setValue(QString::fromLatin1(kInitialTimeMsKey),
                      static_cast<qlonglong>(new_game.time_control.initial.count()));
    settings.setValue(QString::fromLatin1(kIncrementMsKey),
                      static_cast<qlonglong>(new_game.time_control.increment.count()));
    settings.setValue(QString::fromLatin1(kUiLanguageKey), ui_language_to_string(ui_language));
    settings.setValue(QString::fromLatin1(kMotionKey), motion_to_string(motion));
    settings.setValue(QString::fromLatin1(kInspectorVisibleKey), inspector_visible);
    settings.setValue(QString::fromLatin1(kInspectorWidthKey), inspector_width);
    settings.setValue(QString::fromLatin1(kWindowGeometryKey), window_geometry);
    settings.setValue(QString::fromLatin1(kWindowStateKey), window_state);
    settings.sync();
    return settings.status() == QSettings::NoError;
}

QString GuiSettings::validation_error() const {
    const QString trimmed_engine_path = engine_path.trimmed();
    if (trimmed_engine_path.isEmpty()) {
        return QCoreApplication::translate("GuiSettings", "Engine path is required.");
    }
    if (contains_line_break(trimmed_engine_path)) {
        return QCoreApplication::translate("GuiSettings", "Engine path must be a single line.");
    }
    const QFileInfo engine_info{trimmed_engine_path};
    if (!engine_info.exists() || !engine_info.isFile() || !engine_info.isExecutable()) {
        return QCoreApplication::translate("GuiSettings",
                                           "Engine path must point to an executable file.");
    }

    for (const auto& error : QStringList{
             validate_range(hash_mb, min_hash_mb, max_hash_mb, QStringLiteral("Hash")),
             validate_range(threads, min_threads, max_threads, QStringLiteral("Threads")),
             validate_range(multi_pv, min_multi_pv, max_multi_pv, QStringLiteral("MultiPV")),
             validate_range(move_overhead_ms, min_move_overhead_ms, max_move_overhead_ms,
                            QStringLiteral("Move Overhead")),
             validate_range(engine_move_time_ms, min_engine_move_time_ms, max_engine_move_time_ms,
                            QStringLiteral("Engine move time")),
             validate_range(inspector_width, min_inspector_width, max_inspector_width,
                            QCoreApplication::translate("GuiSettings", "Inspector width"))}) {
        if (!error.isEmpty()) {
            return error;
        }
    }

    if (!new_game.is_valid()) {
        return QCoreApplication::translate("GuiSettings", "New game configuration is invalid.");
    }

    const QString trimmed_eval_file = eval_file.trimmed();
    if (contains_line_break(trimmed_eval_file)) {
        return QCoreApplication::translate("GuiSettings", "NNUE file path must be a single line.");
    }
    if (use_nnue) {
        if (trimmed_eval_file.isEmpty()) {
            return QCoreApplication::translate(
                "GuiSettings", "An NNUE file is required when Use NNUE is enabled.");
        }
        const QFileInfo eval_info{trimmed_eval_file};
        if (!eval_info.exists() || !eval_info.isFile() || !eval_info.isReadable()) {
            return QCoreApplication::translate("GuiSettings",
                                               "NNUE file must point to a readable file.");
        }
    }

    return {};
}

bool GuiSettings::is_valid() const { return validation_error().isEmpty(); }

QString GuiSettings::nnue_backend_uci_name() const { return nnue_backend_to_string(nnue_backend); }

QString GuiSettings::nnue_backend_to_string(NnueBackend backend) {
    switch (backend) {
    case NnueBackend::Scalar:
        return QStringLiteral("Scalar");
    case NnueBackend::Neon:
        return QStringLiteral("Neon");
    case NnueBackend::Auto:
        return QStringLiteral("Auto");
    }
    return QStringLiteral("Scalar");
}

GuiSettings::NnueBackend GuiSettings::nnue_backend_from_string(const QString& text,
                                                               NnueBackend fallback) {
    const QString normalized = text.trimmed().toLower();
    if (normalized == QStringLiteral("scalar")) {
        return NnueBackend::Scalar;
    }
    if (normalized == QStringLiteral("neon")) {
        return NnueBackend::Neon;
    }
    if (normalized == QStringLiteral("auto")) {
        return NnueBackend::Auto;
    }
    return fallback;
}

QString GuiSettings::ui_language_to_string(UiLanguage language) {
    switch (language) {
    case UiLanguage::System:
        return QStringLiteral("System");
    case UiLanguage::English:
        return QStringLiteral("English");
    case UiLanguage::Spanish:
        return QStringLiteral("Spanish");
    }
    return QStringLiteral("System");
}

GuiSettings::UiLanguage GuiSettings::ui_language_from_string(const QString& text) {
    const QString normalized = text.trimmed().toLower();
    if (normalized == QStringLiteral("english")) {
        return UiLanguage::English;
    }
    if (normalized == QStringLiteral("spanish")) {
        return UiLanguage::Spanish;
    }
    return UiLanguage::System;
}

QString GuiSettings::motion_to_string(MotionPreference motion) {
    return motion == MotionPreference::Off ? QStringLiteral("Off") : QStringLiteral("System");
}

GuiSettings::MotionPreference GuiSettings::motion_from_string(const QString& text) {
    return text.trimmed().compare(QStringLiteral("off"), Qt::CaseInsensitive) == 0
               ? MotionPreference::Off
               : MotionPreference::System;
}
