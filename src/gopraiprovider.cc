#include "gopraiprovider.h"
#include "gopreditordeck.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkRequest>
#include <QSettings>

namespace {
std::unique_ptr<QSettings> providerSettings(GoPrAiKeySource source)
{
    return std::unique_ptr<QSettings>(new QSettings(
        QSettings::NativeFormat,
        source == GoPrAiKeySource::SystemSettings ? QSettings::SystemScope : QSettings::UserScope,
        QStringLiteral("GorillaPresenter"), QStringLiteral("Gorilla Presenter")));
}
}

QVector<GoPrAiProviderConfig> goPrAiProviderConfigs(GoPrAiKeySource source)
{
    const auto settings = providerSettings(source);
    QVector<GoPrAiProviderConfig> result;
    const QStringList ids = settings->value(QStringLiteral("ai/providers")).toStringList();
    for (const QString &id : ids) {
        const QString prefix = QStringLiteral("ai/providers/%1/").arg(id);
        GoPrAiProviderConfig config;
        config.id = id;
        config.provider = settings->value(prefix + QStringLiteral("provider"), id).toString();
        config.url = settings->value(prefix + QStringLiteral("url")).toString();
        config.apiKey = settings->value(prefix + QStringLiteral("apiKey")).toString();
        config.model = settings->value(prefix + QStringLiteral("model")).toString();
        config.maxTokens = settings->value(prefix + QStringLiteral("maxTokens"), 8192).toInt();
        if (!config.provider.isEmpty())
            result.push_back(config);
    }
    return result;
}

void saveGoPrAiProviderConfigs(GoPrAiKeySource source,
                               const QVector<GoPrAiProviderConfig> &configs)
{
    const auto settings = providerSettings(source);
    const QStringList previous = settings->value(QStringLiteral("ai/providers")).toStringList();
    QStringList ids;
    for (const auto &config : configs) {
        if (config.id.trimmed().isEmpty() || config.provider.trimmed().isEmpty())
            continue;
        ids.push_back(config.id);
        const QString prefix = QStringLiteral("ai/providers/%1/").arg(config.id);
        settings->setValue(prefix + QStringLiteral("provider"), config.provider);
        settings->setValue(prefix + QStringLiteral("url"), config.url);
        settings->setValue(prefix + QStringLiteral("apiKey"), config.apiKey);
        settings->setValue(prefix + QStringLiteral("model"), config.model);
        settings->setValue(prefix + QStringLiteral("maxTokens"), config.maxTokens);
    }
    for (const QString &id : previous)
        if (!ids.contains(id))
            settings->remove(QStringLiteral("ai/providers/%1").arg(id));
    settings->setValue(QStringLiteral("ai/providers"), ids);
    settings->sync();
}

namespace {
QString networkFailure(QNetworkReply *reply, const QByteArray &body)
{
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 401 || status == 403)
        return QStringLiteral("Authentication failed (HTTP %1). Check the API key in Settings → AI providers.")
            .arg(status);
    if (status == 429) {
        QJsonParseError parse;
        const QJsonDocument document = QJsonDocument::fromJson(body, &parse);
        if (parse.error == QJsonParseError::NoError && document.isObject()) {
            const QJsonObject detail = document.object().value(QStringLiteral("error")).toObject();
            const QString message = detail.value(QStringLiteral("message")).toString();
            if (!message.isEmpty())
                return QStringLiteral("Provider rate limit or quota reached (HTTP 429): %1")
                    .arg(message);
        }
        return QStringLiteral("Provider rate limit or quota reached (HTTP 429). Check API usage, credits and spend limits.");
    }
    if (reply->error() == QNetworkReply::AuthenticationRequiredError)
        return QStringLiteral("The provider requires authentication. Check the API key in Settings → AI providers.");
    return reply->errorString();
}

bool parseGenerated(const QString &text, QJsonObject *object, QString *error)
{
    QString content = text.trimmed();
    if (content.startsWith("```")) {
        const int firstLine = content.indexOf('\n');
        const int lastFence = content.lastIndexOf("```");
        if (firstLine >= 0 && lastFence > firstLine)
            content = content.mid(firstLine + 1, lastFence - firstLine - 1).trimmed();
    }
    QJsonParseError parse;
    const QJsonDocument document = QJsonDocument::fromJson(content.toUtf8(), &parse);
    if (parse.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) *error = QStringLiteral("AI returned invalid JSON: ") + parse.errorString();
        return false;
    }
    GoPrEditorDeck deck;
    if (!deck.load(document.toJson())) {
        if (error) *error = QStringLiteral("AI returned invalid Gorilla JSON: ") + deck.errorString();
        return false;
    }
    if (object) *object = document.object();
    return true;
}

QJsonObject parseApiObject(const QByteArray &body, QString *error)
{
    QJsonParseError parse;
    const QJsonDocument document = QJsonDocument::fromJson(body, &parse);
    if (parse.error != QJsonParseError::NoError || !document.isObject()) {
        if (error) *error = QStringLiteral("AI provider returned invalid JSON: ") + parse.errorString();
        return QJsonObject();
    }
    const QJsonObject object = document.object();
    if (object.contains("error")) {
        const QJsonObject detail = object.value("error").toObject();
        if (error) *error = detail.value("message").toString(QStringLiteral("AI provider returned an error."));
        return QJsonObject();
    }
    return object;
}

QString openAiContent(const QJsonObject &response, QString *error)
{
    const QJsonArray choices = response.value("choices").toArray();
    if (choices.isEmpty()) {
        if (error) *error = QStringLiteral("OpenAI response contains no choices.");
        return QString();
    }
    const QString content = choices.first().toObject().value("message").toObject().value("content").toString();
    if (content.isEmpty() && error) *error = QStringLiteral("OpenAI response contains no message content.");
    return content;
}

QString anthropicContent(const QJsonObject &response, QString *error)
{
    const QJsonArray content = response.value("content").toArray();
    if (content.isEmpty()) {
        if (error) *error = QStringLiteral("Anthropic response contains no content.");
        return QString();
    }
    const QString text = content.first().toObject().value("text").toString();
    if (text.isEmpty() && error) *error = QStringLiteral("Anthropic response contains no text.");
    return text;
}
}

GoPrOpenAiProvider::GoPrOpenAiProvider(const GoPrAiProviderConfig &config, QObject *parent)
    : GoPrAiProvider(parent), mApiKey(config.apiKey.trimmed()),
      mModel(config.model.isEmpty() ? QStringLiteral("gpt-4o-mini") : config.model),
      mMaxTokens(config.maxTokens > 0 ? config.maxTokens : 8192),
      mUrl(config.url.isEmpty() ? QUrl(QStringLiteral("https://api.openai.com/v1/chat/completions"))
                                : QUrl(config.url))
{
}

void GoPrOpenAiProvider::edit(const GoPrAiRequest &request)
{
    QNetworkRequest network(mUrl);
    network.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    network.setRawHeader("Authorization", QByteArray("Bearer ") + mApiKey.toUtf8());
    const QString system = QStringLiteral("Return only one valid Gorilla Presenter JSON object. "
                                          "Preserve unknown fields unless the instruction changes them.");
    const QJsonObject payload{
        {"model", mModel},
        {"messages", QJsonArray{
            QJsonObject{{"role", "system"}, {"content", system}},
            QJsonObject{{"role", "user"}, {"content", request.instruction + "\n\n" +
                QString::fromUtf8(QJsonDocument(request.presentation).toJson(QJsonDocument::Compact))}}}},
        {"max_tokens", mMaxTokens},
        {"temperature", 0.2}};
    QNetworkReply *reply = mNetwork.post(network, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray body = reply->readAll();
        GoPrAiResult result;
        if (reply->error() != QNetworkReply::NoError) result.error = networkFailure(reply, body);
        else {
            const QJsonObject response = parseApiObject(body, &result.error);
            const QString content = response.isEmpty() ? QString() : openAiContent(response, &result.error);
            if (!response.isEmpty() && !content.isEmpty()
                && parseGenerated(content, &result.presentation, &result.error))
                result.ok = true;
        }
        reply->deleteLater(); emit finished(result);
    });
}

GoPrAnthropicProvider::GoPrAnthropicProvider(const GoPrAiProviderConfig &config, QObject *parent)
    : GoPrAiProvider(parent), mApiKey(config.apiKey.trimmed()),
      mModel(config.model.isEmpty() ? QStringLiteral("claude-3-5-sonnet-latest") : config.model),
      mMaxTokens(config.maxTokens > 0 ? config.maxTokens : 8192),
      mUrl(config.url.isEmpty() ? QUrl(QStringLiteral("https://api.anthropic.com/v1/messages"))
                                : QUrl(config.url))
{
}

void GoPrAnthropicProvider::edit(const GoPrAiRequest &request)
{
    QNetworkRequest network(mUrl);
    network.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    network.setRawHeader("x-api-key", mApiKey.toUtf8());
    network.setRawHeader("anthropic-version", "2023-06-01");
    const QJsonObject payload{
        {"model", mModel}, {"max_tokens", mMaxTokens},
        {"system", QStringLiteral("Return only one valid Gorilla Presenter JSON object.")},
        {"messages", QJsonArray{QJsonObject{{"role", "user"}, {"content", request.instruction + "\n\n" +
            QString::fromUtf8(QJsonDocument(request.presentation).toJson(QJsonDocument::Compact))}}}}};
    QNetworkReply *reply = mNetwork.post(network, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const QByteArray body = reply->readAll();
        GoPrAiResult result;
        if (reply->error() != QNetworkReply::NoError) result.error = networkFailure(reply, body);
        else {
            const QJsonObject response = parseApiObject(body, &result.error);
            const QString content = response.isEmpty() ? QString() : anthropicContent(response, &result.error);
            if (!response.isEmpty() && !content.isEmpty()
                && parseGenerated(content, &result.presentation, &result.error))
                result.ok = true;
        }
        reply->deleteLater(); emit finished(result);
    });
}

std::unique_ptr<GoPrAiProvider> GoPrAiProviderFactory::create(const QString &provider,
                                                               QObject *parent)
{
    for (const GoPrAiKeySource source : {GoPrAiKeySource::LocalSettings,
                                         GoPrAiKeySource::SystemSettings}) {
        const auto configs = goPrAiProviderConfigs(source);
        for (const auto &config : configs)
            if (config.id == provider)
                return create(config, parent);
    }
    return nullptr;
}

QStringList GoPrAiProviderFactory::configuredProviders()
{
    QStringList result;
    for (const GoPrAiKeySource source : {GoPrAiKeySource::LocalSettings,
                                         GoPrAiKeySource::SystemSettings}) {
        const auto configs = goPrAiProviderConfigs(source);
        for (const auto &config : configs)
            if (!result.contains(config.id))
                result.append(config.id);
    }
    return result;
}

std::unique_ptr<GoPrAiProvider> GoPrAiProviderFactory::create(const GoPrAiProviderConfig &config,
                                                               QObject *parent)
{
    if (config.apiKey.trimmed().isEmpty())
        return nullptr;
    const QString kind = config.provider.isEmpty() ? config.id : config.provider;
    if (kind.compare(QStringLiteral("openai"), Qt::CaseInsensitive) == 0)
        return std::unique_ptr<GoPrAiProvider>(new GoPrOpenAiProvider(config, parent));
    if (kind.compare(QStringLiteral("anthropic"), Qt::CaseInsensitive) == 0
        || kind.compare(QStringLiteral("claude"), Qt::CaseInsensitive) == 0)
        return std::unique_ptr<GoPrAiProvider>(new GoPrAnthropicProvider(config, parent));
    return nullptr;
}

std::unique_ptr<GoPrAiProvider> GoPrAiProviderFactory::create(const QString &provider,
                                                               GoPrAiKeySource source,
                                                               QObject *parent)
{
    // Provider settings are stored as entries in ai/providers. Resolve the
    // selected entry through the same loader used by the Settings page so the
    // explicit local/system source choice cannot silently fall back to a
    // legacy flat key layout or to the other settings scope.
    const auto configs = goPrAiProviderConfigs(source);
    for (const auto &config : configs) {
        if (config.id == provider)
            return create(config, parent);
    }
    return nullptr;
}

std::unique_ptr<GoPrAiProvider> GoPrAiProviderFactory::create(const QString &provider,
                                                               const QString &apiKey,
                                                               const QString &model,
                                                               QObject *parent)
{
    if (apiKey.isEmpty())
        return nullptr;
    GoPrAiProviderConfig config;
    config.id = provider;
    config.provider = provider;
    config.apiKey = apiKey;
    config.model = model;
    return create(config, parent);
}
