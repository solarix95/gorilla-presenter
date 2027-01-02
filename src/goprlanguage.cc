#include "goprlanguage.h"

#include <QApplication>
#include <QLocale>
#include <QSettings>
#include <QTranslator>

void goPrInstallLanguage(QApplication &application)
{
    const QSettings settings;
    const QString configured = settings.value(QStringLiteral("ui/language"),
                                              QStringLiteral("system")).toString();
    QString language = configured;
    if (language == QStringLiteral("system"))
        language = QLocale::system().language() == QLocale::German
            ? QStringLiteral("de") : QStringLiteral("en");

    // Keep the translator alive for the lifetime of QApplication. A child
    // object is sufficient and avoids global ownership during shutdown.
    auto *translator = new QTranslator(&application);
    if (translator->load(QStringLiteral(":/translations/gorilla-presenter_%1.qm").arg(language)))
        application.installTranslator(translator);
    else
        delete translator;
}
