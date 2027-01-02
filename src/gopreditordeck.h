#ifndef GOPREDITORDECK_H
#define GOPREDITORDECK_H

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>

// Mutable, lossless view of the editor JSON.  The model deliberately operates
// on source slides rather than GoPrPresentation's expanded playback steps, so
// a slide and all of its reveal steps always move together.
class GoPrEditorDeck
{
public:
    bool load(const QByteArray &json);
    QString errorString() const;

    int slideCount() const;
    QJsonObject slide(int index) const;
    bool setSlide(int index, const QJsonObject &slide);
    int addSlide(int after, const QJsonObject &slide = QJsonObject());
    int duplicateSlide(int index);
    bool removeSlide(int index);
    bool moveSlide(int from, int to);
    int sourceSlideForPlayback(int playbackIndex, int *revealStep = nullptr) const;

    QJsonObject settings() const;
    void setSettings(const QJsonObject &settings);
    QJsonObject breakOverride() const;
    void setBreakOverride(const QJsonObject &settings);
    void addResource(const QString &name, const QString &base64Content);

    QJsonObject snapshot() const;
    QByteArray json() const;
    bool isDirty() const;
    bool save(const QString &path, bool markClean = true);

private:
    QJsonObject mRoot;
    QJsonObject mClean;
    QString mError;
};

#endif
