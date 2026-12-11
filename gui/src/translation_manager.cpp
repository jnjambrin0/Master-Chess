#include "translation_manager.hpp"

#include <QCoreApplication>
#include <QLocale>
#include <QTranslator>

#include <array>
#include <memory>

namespace {

// The application owns one translator, replaced only on the GUI thread.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables)
std::unique_ptr<QTranslator> current_translator;

// Keep the self-authored standard-button translations in our Linguist catalogs.
[[maybe_unused]] constexpr std::array kStandardButtons{
    QT_TRANSLATE_NOOP("QPlatformTheme", "OK"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "Save"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "Save All"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "Open"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "&Yes"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "Yes to &All"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "&No"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "N&o to All"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "Abort"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "Retry"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "Ignore"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "Close"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "Cancel"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "Discard"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "Help"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "Apply"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "Reset"),
    QT_TRANSLATE_NOOP("QPlatformTheme", "Restore Defaults")};

// Qt supplies these accessible labels for the native inspector close button.
[[maybe_unused]] constexpr std::array kDockLabels{
    QT_TRANSLATE_NOOP("QDockWidget", "Close"),
    QT_TRANSLATE_NOOP("QDockWidget", "Closes the dock widget")};

[[nodiscard]] bool wants_spanish(GuiSettings::UiLanguage language) {
    if (language == GuiSettings::UiLanguage::Spanish) {
        return true;
    }
    return language == GuiSettings::UiLanguage::System &&
           QLocale::system().language() == QLocale::Spanish;
}

} // namespace

bool apply_application_language(GuiSettings::UiLanguage language) {
    if (QCoreApplication::instance() == nullptr) {
        return false;
    }
    if (current_translator != nullptr) {
        QCoreApplication::removeTranslator(current_translator.get());
        current_translator.reset();
    }
    auto translator = std::make_unique<QTranslator>();
    const auto catalog = wants_spanish(language) ? QStringLiteral(":/i18n/localchessengine_es.qm")
                                                 : QStringLiteral(":/i18n/localchessengine_en.qm");
    if (!translator->load(catalog)) {
        return false;
    }
    QCoreApplication::installTranslator(translator.get());
    current_translator = std::move(translator);
    return true;
}
