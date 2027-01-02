#include "gopreditordeck.h"

#include <QJsonDocument>
#include <QSaveFile>

bool GoPrEditorDeck::load(const QByteArray &json)
{
    QJsonParseError parse;
    const QJsonDocument document = QJsonDocument::fromJson(json, &parse);
    if (parse.error != QJsonParseError::NoError) {
        mError = QStringLiteral("JSON error at byte %1: %2")
                     .arg(parse.offset).arg(parse.errorString());
        return false;
    }
    if (!document.isObject()) {
        mError = QStringLiteral("Expected a JSON object.");
        return false;
    }
    const QJsonObject root = document.object();
    if (!root.value("settings").isObject() || !root.value("slides").isArray()
        || root.value("slides").toArray().isEmpty()) {
        mError = QStringLiteral("Expected a settings object and a non-empty slides array.");
        return false;
    }
    const QJsonArray slides = root.value("slides").toArray();
    for (int i = 0; i < slides.size(); ++i) {
        if (!slides.at(i).isObject()) {
            mError = QStringLiteral("Slide %1 must be an object.").arg(i + 1);
            return false;
        }
        const QJsonValue reveal = slides.at(i).toObject().value("reveal");
        if (!reveal.isUndefined() && !reveal.isArray()) {
            mError = QStringLiteral("Slide %1 needs an array of HTML fragments for reveal.").arg(i + 1);
            return false;
        }
        for (const QJsonValue &fragment : reveal.toArray()) {
            if (!fragment.isString()) {
                mError = QStringLiteral("Slide %1 contains a non-text reveal fragment.").arg(i + 1);
                return false;
            }
        }
    }
    mRoot = root;
    mClean = root;
    mError.clear();
    return true;
}

QString GoPrEditorDeck::errorString() const { return mError; }
int GoPrEditorDeck::slideCount() const { return mRoot.value("slides").toArray().size(); }

QJsonObject GoPrEditorDeck::slide(int index) const
{
    const QJsonArray slides = mRoot.value("slides").toArray();
    return index >= 0 && index < slides.size() ? slides.at(index).toObject() : QJsonObject();
}

bool GoPrEditorDeck::setSlide(int index, const QJsonObject &slide)
{
    QJsonArray slides = mRoot.value("slides").toArray();
    if (index < 0 || index >= slides.size())
        return false;
    slides.replace(index, slide);
    mRoot.insert("slides", slides);
    return true;
}

int GoPrEditorDeck::addSlide(int after, const QJsonObject &slide)
{
    QJsonArray slides = mRoot.value("slides").toArray();
    const int index = qBound(0, after + 1, slides.size());
    slides.insert(index, slide);
    mRoot.insert("slides", slides);
    return index;
}

int GoPrEditorDeck::duplicateSlide(int index)
{
    if (index < 0 || index >= slideCount())
        return -1;
    return addSlide(index, slide(index));
}

bool GoPrEditorDeck::removeSlide(int index)
{
    QJsonArray slides = mRoot.value("slides").toArray();
    if (slides.size() <= 1 || index < 0 || index >= slides.size())
        return false;
    slides.removeAt(index);
    mRoot.insert("slides", slides);
    return true;
}

bool GoPrEditorDeck::moveSlide(int from, int to)
{
    QJsonArray slides = mRoot.value("slides").toArray();
    if (from < 0 || from >= slides.size() || to < 0 || to >= slides.size())
        return false;
    if (from == to)
        return true;
    const QJsonValue moved = slides.at(from);
    slides.removeAt(from);
    slides.insert(to, moved);
    mRoot.insert("slides", slides);
    return true;
}

int GoPrEditorDeck::sourceSlideForPlayback(int playbackIndex, int *revealStep) const
{
    if (revealStep)
        *revealStep = 0;
    if (playbackIndex < 0)
        return -1;
    int position = 0;
    for (int source = 0; source < slideCount(); ++source) {
        const QJsonValue revealValue = slide(source).value("reveal");
        const int steps = revealValue.isArray() ? revealValue.toArray().size() : 0;
        if (playbackIndex <= position + steps) {
            if (revealStep)
                *revealStep = playbackIndex - position;
            return source;
        }
        position += steps + 1;
    }
    return -1;
}

QJsonObject GoPrEditorDeck::settings() const { return mRoot.value("settings").toObject(); }

void GoPrEditorDeck::setSettings(const QJsonObject &settings)
{
    mRoot.insert("settings", settings);
}

QJsonObject GoPrEditorDeck::breakOverride() const
{
    return settings().value("break-screen").toObject();
}

void GoPrEditorDeck::setBreakOverride(const QJsonObject &overrideSettings)
{
    QJsonObject deckSettings = settings();
    if (overrideSettings.isEmpty())
        deckSettings.remove("break-screen");
    else
        deckSettings.insert("break-screen", overrideSettings);
    setSettings(deckSettings);
}

void GoPrEditorDeck::addResource(const QString &name, const QString &base64Content)
{
    QJsonArray resources = mRoot.value("resources").toArray();
    resources.append(QJsonObject{{"name", name}, {"content", base64Content}});
    mRoot.insert("resources", resources);
}

QJsonObject GoPrEditorDeck::snapshot() const { return mRoot; }

QByteArray GoPrEditorDeck::json() const
{
    return QJsonDocument(mRoot).toJson();
}

bool GoPrEditorDeck::isDirty() const { return mRoot != mClean; }

bool GoPrEditorDeck::save(const QString &path, bool markClean)
{
    QSaveFile file(path);
    const QByteArray data = json();
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        mError = file.errorString();
        return false;
    }
    if (markClean)
        mClean = mRoot;
    mError.clear();
    return true;
}
