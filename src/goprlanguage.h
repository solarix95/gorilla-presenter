#ifndef GOPRLANGUAGE_H
#define GOPRLANGUAGE_H

class QApplication;

// Installs the selected application translator. The selection is persisted in
// QSettings under ui/language and is intentionally applied before any widgets
// are constructed.
void goPrInstallLanguage(QApplication &application);

#endif
