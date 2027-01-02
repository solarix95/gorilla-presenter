#include "goprpresentation.h"
#include "goprabstractsource.h"
#include <QJsonDocument>
#include <QSize>
#include <QStringList>

//-------------------------------------------------------------------------------------------------
GoPrPresentation::GoPrPresentation(GoPrAbstractSource *source)
    : mSource(source), mCurrentSlide(-1)
{
}

//-------------------------------------------------------------------------------------------------
GoPrPresentation::~GoPrPresentation()
{
    if (mSource)
        delete mSource;
}

//-------------------------------------------------------------------------------------------------
void GoPrPresentation::init()
{
    if (mSource) {
        mSource->setPresentation(*this);
        mSource->init();
    }
}

//-------------------------------------------------------------------------------------------------
bool GoPrPresentation::fromJson(const QByteArray &buffer)
{
    QJsonParseError error;
    const auto d = QJsonDocument::fromJson(buffer, &error);
    if (error.error != QJsonParseError::NoError) {
        mLastError = tr("JSON error at byte %1: %2").arg(error.offset).arg(error.errorString());
        return false;
    }
    return fromVariant(d.toVariant());
}

//-------------------------------------------------------------------------------------------------
bool GoPrPresentation::fromVariant(const QVariant &variant)
{
    const auto map = variant.toMap();
    if (map.value("settings").userType() != QMetaType::QVariantMap ||
        map.value("slides").userType() != QMetaType::QVariantList || map.value("slides").toList().isEmpty()) {
        mLastError = tr("Expected a settings object and a non-empty slides array.");
        return false;
    }
    const auto slides = map.value("slides").toList();
    const QVariantMap masters = map.value("masters").toMap();
    QVariantList steps;
    for (int i = 0; i < slides.size(); ++i) {
        if (slides.at(i).userType() != QMetaType::QVariantMap) {
            mLastError = tr("Slide %1 must be an object.").arg(i + 1);
            return false;
        }
        auto slide = slides.at(i).toMap();
        // A slide may inherit a reusable layout from the top-level masters
        // map.  Explicit slide fields always win over master values.
        const QString masterName = slide.value("master").toString();
        if (!masterName.isEmpty()) {
            const QVariant masterValue = masters.value(masterName);
            if (masterValue.userType() != QMetaType::QVariantMap) {
                mLastError = tr("Slide %1 references unknown master '%2'.").arg(i + 1).arg(masterName);
                return false;
            }
            const QVariantMap master = masterValue.toMap();
            for (auto it = master.cbegin(); it != master.cend(); ++it) {
                if (!slide.contains(it.key()))
                    slide.insert(it.key(), it.value());
            }
        }
        const auto reveal = slide.value("reveal", QVariantList());
        if (reveal.userType() != QMetaType::QVariantList) {
            mLastError = tr("Slide %1 needs an array of HTML fragments for reveal.").arg(i + 1);
            return false;
        }
        // Share the fragment list across steps so long reveals do not duplicate HTML.
        const auto fragments = reveal.toList();
        for (int step = 0; step <= fragments.size(); ++step) {
            if (step && fragments.at(step - 1).userType() != QMetaType::QString) {
                mLastError = tr("Slide %1 contains a non-text reveal fragment.").arg(i + 1);
                return false;
            }
            slide.insert("_visibleFragments", step);
            steps.append(slide);
        }
    }
    mLastError.clear();
    mAttributs = map.value("settings").toMap();
    mSlides    = steps;
    // Keep the rehearsal position when a saved deck loses its final slides.
    mCurrentSlide = qMin(mCurrentSlide, slideCount() - 1);
    mResources.clear();

    QVariantList resources = map.value("resources").toList();
    foreach( QVariant resource, resources) {
        QVariantMap resInfo = resource.toMap();
        mResources[resInfo.value("name").toString()] = resInfo.value("content").toString();
    }

    emit changed(-1);
    return true;
}

//-------------------------------------------------------------------------------------------------
QString GoPrPresentation::lastError() const
{
    return mLastError;
}

//-------------------------------------------------------------------------------------------------
bool GoPrPresentation::setCurrentSlide(int index)
{
    if (mCurrentSlide == index || index < 0 || index >= mSlides.count())
        return false;

    int old = mCurrentSlide;
    mCurrentSlide = index;
    emit currentChanged(this, old, mCurrentSlide);
    return true;
}

//-------------------------------------------------------------------------------------------------
bool GoPrPresentation::nextSlide()
{
    return setCurrentSlide(mCurrentSlide+1);;
}

//-------------------------------------------------------------------------------------------------
bool GoPrPresentation::prevSlide()
{
    return setCurrentSlide(mCurrentSlide-1);;
}

//-------------------------------------------------------------------------------------------------
int GoPrPresentation::currentSlide() const
{
    return mCurrentSlide;
}

//-------------------------------------------------------------------------------------------------
QString GoPrPresentation::title() const
{
    return (mSource ? mSource->name() : QString());
}

//-------------------------------------------------------------------------------------------------
QString GoPrPresentation::url() const
{
    return (mSource ? mSource->url() : QString());
}

//-------------------------------------------------------------------------------------------------
QVariant GoPrPresentation::attribute(const QString &key, const QVariant &defaultValue) const
{
    return mAttributs.value(key,defaultValue);
}

//-------------------------------------------------------------------------------------------------
QString GoPrPresentation::attribute(const QString &key, const QString &defaultValue) const
{
    if (!mAttributs.contains(key))
        return defaultValue;
    return mAttributs.value(key).toString();
}

//-------------------------------------------------------------------------------------------------
QSize GoPrPresentation::attribute(const QString &key, const QSize &defaultValue) const
{
    if (!mAttributs.contains(key))
        return defaultValue;

    QString     sizeString = mAttributs.value(key).toString();
    QStringList parts      = sizeString.split("x");
    if (parts.count() != 2)
        return defaultValue;
    return QSize(parts[0].toInt(),parts[1].toInt());
}

//-------------------------------------------------------------------------------------------------
QColor GoPrPresentation::attribute(const QString &key, const QColor &defaultValue) const
{
    if (!mAttributs.contains(key))
        return defaultValue;
    QString colorString = mAttributs.value(key).toString();
    return QColor(colorString);
}

//-------------------------------------------------------------------------------------------------
int GoPrPresentation::slideCount() const
{
    return mSlides.count();
}

//-------------------------------------------------------------------------------------------------
QVariant GoPrPresentation::slideString(int index, const QString &key, const QString &defaultValue) const
{
    QString retDefault = attribute(key,defaultValue);
    if (index < 0 || index >= mSlides.count())
        return defaultValue;
    if (!mSlides[index].toMap().contains(key))
        return retDefault;
    return mSlides[index].toMap().value(key);
}

//-------------------------------------------------------------------------------------------------
QColor GoPrPresentation::slideColor(int index, const QString &key, const QColor &defaultValue) const
{
    QColor retDefault = attribute(key,defaultValue);
    if (index < 0 || index >= mSlides.count())
        return retDefault;
    if (!mSlides[index].toMap().contains(key))
        return retDefault;
    return QColor(mSlides[index].toMap().value(key).toString());
}

//-------------------------------------------------------------------------------------------------
QString GoPrPresentation::resourceContent(const QString &name, bool binaryData) const
{
    if (mResources.contains(name))
        return mResources.value(name,QString());

    const QString data = mSource ? mSource->content(name, binaryData) : QString();
    if (data.isEmpty())
        emit resourceUnavailable(name);
    return data;
}
