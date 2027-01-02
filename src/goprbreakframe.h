#ifndef GOPRBREAKFRAME_H
#define GOPRBREAKFRAME_H

#include <QColor>
#include <QFrame>
#include <QJsonArray>
#include <QJsonObject>
#include <QSettings>

class GoPrOpenglViewer;
class GoPrPlayer;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;

class GoPrBreakFrame : public QFrame
{
    Q_OBJECT

public:
    explicit GoPrBreakFrame(GoPrOpenglViewer &viewer, GoPrPlayer &player, QWidget *parent);
    QJsonArray baseLogos() const;
    QColor baseBackground() const;

private:
    void hideEvent(QHideEvent *event) override;
    void readArguments();
    void selectSource();
    void showLogo(int index);
    void storeLogo();
    void apply();
    void saveAs();
    void updatePreview();
    void updateColorButton();
    QColor background() const;
    const QJsonArray &logos() const;

    GoPrOpenglViewer &mViewer;
    GoPrOpenglViewer *mPreview = nullptr;
    QSettings mSettings;
    QColor mDefaultColor;
    QColor mArgumentColor;
    QJsonArray mReady;
    QColor mReadyColor;
    QJsonObject mOverlay;
    QString mDeckPath;
    QPushButton *mPreviewToggle;
    QPushButton *mColor;
    QPushButton *mResetColor;
    QJsonArray mDefaults;
    QJsonArray mArguments;
    QStringList mArgumentFiles;
    QRadioButton *mCommand;
    QComboBox *mSelector;
    QPushButton *mAdd;
    QPushButton *mRemove;
    QPushButton *mSave;
    QLabel *mStatus;
    QWidget *mFields;
    QLineEdit *mFront;
    QLineEdit *mBack;
    QDoubleSpinBox *mScale;
    QDoubleSpinBox *mPosition[3];
    QDoubleSpinBox *mSpin[3];
};

#endif // GOPRBREAKFRAME_H
