#ifndef GOPRAIPROVIDER_H
#define GOPRAIPROVIDER_H

#include <QObject>
#include <QJsonObject>
#include <QNetworkReply>
#include <QUrl>
#include <QStringList>
#include <QVector>
#include <memory>

enum class GoPrAiKeySource { SystemSettings, LocalSettings };

struct GoPrAiProviderConfig {
    QString id;
    // Concrete provider kind ("openai" or "anthropic").  id is the
    // user-configured entry identifier and is intentionally not the kind.
    QString provider;
    QString url;
    QString apiKey;
    QString model;
    int maxTokens = 8192;
};

QVector<GoPrAiProviderConfig> goPrAiProviderConfigs(GoPrAiKeySource source);
void saveGoPrAiProviderConfigs(GoPrAiKeySource source,
                               const QVector<GoPrAiProviderConfig> &configs);

struct GoPrAiRequest {
    QString instruction;
    QJsonObject presentation;
};

struct GoPrAiResult {
    bool ok = false;
    QJsonObject presentation;
    QString error;
};

class GoPrAiProvider : public QObject
{
    Q_OBJECT
public:
    explicit GoPrAiProvider(QObject *parent = nullptr) : QObject(parent) {}
    ~GoPrAiProvider() override = default;

    virtual QString id() const = 0;
    virtual QString displayName() const = 0;
    virtual void edit(const GoPrAiRequest &request) = 0;

signals:
    void finished(const GoPrAiResult &result);
};

class GoPrOpenAiProvider final : public GoPrAiProvider
{
    Q_OBJECT
public:
    explicit GoPrOpenAiProvider(const GoPrAiProviderConfig &config,
                                QObject *parent = nullptr);
    QString id() const override { return QStringLiteral("openai"); }
    QString displayName() const override { return QStringLiteral("OpenAI / ChatGPT"); }
    void edit(const GoPrAiRequest &request) override;

private:
    QString mApiKey;
    QString mModel;
    int mMaxTokens = 8192;
    QUrl mUrl;
    QNetworkAccessManager mNetwork;
};

class GoPrAnthropicProvider final : public GoPrAiProvider
{
    Q_OBJECT
public:
    explicit GoPrAnthropicProvider(const GoPrAiProviderConfig &config,
                                   QObject *parent = nullptr);
    QString id() const override { return QStringLiteral("anthropic"); }
    QString displayName() const override { return QStringLiteral("Anthropic / Claude"); }
    void edit(const GoPrAiRequest &request) override;

private:
    QString mApiKey;
    QString mModel;
    int mMaxTokens = 8192;
    QUrl mUrl;
    QNetworkAccessManager mNetwork;
};

class GoPrAiProviderFactory
{
public:
    // Reads a configured provider from the application settings. Providers are
    // deliberately opt-in: an empty configured-provider list is valid.
    static std::unique_ptr<GoPrAiProvider> create(const QString &provider,
                                                   QObject *parent = nullptr);
    static QStringList configuredProviders();
    static std::unique_ptr<GoPrAiProvider> create(const GoPrAiProviderConfig &config,
                                                   QObject *parent = nullptr);
    static std::unique_ptr<GoPrAiProvider> create(const QString &provider,
                                                   GoPrAiKeySource source,
                                                   QObject *parent = nullptr);
    // Used when the user supplied a key for one request and chose not to persist it.
    static std::unique_ptr<GoPrAiProvider> create(const QString &provider,
                                                   const QString &apiKey,
                                                   const QString &model,
                                                   QObject *parent = nullptr);
};

#endif
