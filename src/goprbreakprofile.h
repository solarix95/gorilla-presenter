#ifndef GOPRBREAKPROFILE_H
#define GOPRBREAKPROFILE_H

#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonObject>
#include <QVariant>

namespace GoPrBreakProfile {
inline QJsonObject newLogo()
{
    // Match the controller's centred logo at the parked camera position.
    return {{"pos", "0,0,-5"}, {"scale", 0.6}, {"spin", "0,0.5,0"}};
}

inline bool validVector(const QString &value)
{
    const auto parts = value.split(',');
    if (parts.size() != 3)
        return false;
    for (const auto &part : parts) {
        bool ok = false;
        const float number = part.toFloat(&ok);
        if (!ok || !qIsFinite(number))
            return false;
    }
    return true;
}

struct Overlay
{
    Overlay(const QJsonArray &logos, const QColor &background)
        : logos(logos), background(background)
    {
    }

    QJsonArray logos;
    QColor background;
    bool invalid = false;

    void apply(const QJsonObject &settings, const QString &deckPath)
    {
        if (settings.contains("background")) {
            const QColor colour(settings.value("background").toString());
            if (colour.isValid())
                background = colour;
            else
                invalid = true;
        }

        const auto entries = settings.value("logos");
        if (entries.isUndefined())
            return;
        if (!entries.isArray()) {
            invalid = true;
            return;
        }

        // Match the original slots, before incomplete logos are filtered for playback.
        const auto changes = entries.toArray();
        for (int i = 0; i < changes.size(); ++i) {
            if (!changes.at(i).isObject()) {
                invalid = true;
                continue;
            }
            const auto patch = changes.at(i).toObject();
            if (patch.isEmpty())
                continue;
            auto logo = i < logos.size() ? logos.at(i).toObject() : newLogo();
            for (auto it = patch.begin(); it != patch.end(); ++it) {
                const auto key = it.key();
                const auto value = it.value();
                if (key == "front" || key == "back") {
                    const QString name = value.toString();
                    if (key == "back" && value.isString() && name.isEmpty()) {
                        logo.insert(key, name);
                        continue;
                    }
                    // Only resolve paths supplied by the deck. Inherited paths
                    // already belong to the selected base profile.
                    const QString prefix = "stream://";
                    const bool stream = name.startsWith(prefix);
#ifndef WITH_OPENCV
                    if (stream) {
                        invalid = true;
                        continue;
                    }
#endif
                    const QString file = stream ? name.mid(prefix.size()) : name;
                    const QString path = QFileInfo(deckPath).dir().absoluteFilePath(file);
                    if (stream && file.startsWith(':') && file.size() > 1)
                        logo.insert(key, name);
                    else if (!file.isEmpty() && (stream ? QFileInfo(path).isFile() : QImageReader(path).canRead()))
                        logo.insert(key, stream ? prefix + path : path);
                    else
                        invalid = true;
                } else if (key == "scale") {
                    const float scale = value.toVariant().toFloat();
                    if (qIsFinite(scale) && scale != 0)
                        logo.insert(key, value);
                    else
                        invalid = true;
                } else if (key == "spin" || key == "pos") {
                    if (validVector(value.toString()))
                        logo.insert(key, value);
                    else
                        invalid = true;
                }
            }
            if (i < logos.size())
                logos.replace(i, logo);
            else if (!logo.value("front").toString().isEmpty())
                logos.append(logo);
            else
                invalid = true;
        }
    }
};
}

#endif
