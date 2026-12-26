#ifndef GOPRICONS_H
#define GOPRICONS_H

class QPushButton;
class QString;

namespace GoPrIcons {
enum Symbol { Previous, Next, Add, Remove, Preview, Pause, Resume, SaveAs, Alarm, Reset };
void apply(QPushButton *button, Symbol symbol, const QString &label);
}

#endif
