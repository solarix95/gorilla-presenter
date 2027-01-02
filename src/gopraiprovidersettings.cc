#include "gopraiprovidersettings.h"
#include "gopraiprovider.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSharedPointer>
#include <QSpinBox>
#include <QSplitter>
#include <QSignalBlocker>
#include <QUuid>
#include <QVBoxLayout>

GoPrAiProviderSettingsPage::GoPrAiProviderSettingsPage(QWidget *parent)
    : QWidget(parent)
{
    auto *root = new QVBoxLayout(this);
    auto *scopeRow = new QHBoxLayout;
    scopeRow->addWidget(new QLabel(tr("Store provider settings in:"), this));
    auto *scope = new QComboBox(this);
    scope->setObjectName(QStringLiteral("aiSettingsScope"));
    scope->addItem(tr("Local Gorilla-Presenter settings"),
                   static_cast<int>(GoPrAiKeySource::LocalSettings));
    scope->addItem(tr("System settings"), static_cast<int>(GoPrAiKeySource::SystemSettings));
    scopeRow->addWidget(scope, 1);
    root->addLayout(scopeRow);

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    auto *left = new QWidget(splitter);
    auto *leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    auto *list = new QListWidget(left);
    list->setObjectName(QStringLiteral("aiProviderList"));
    leftLayout->addWidget(list, 1);
    auto *buttons = new QHBoxLayout;
    auto *add = new QPushButton(tr("Add…"), left);
    auto *remove = new QPushButton(tr("Remove"), left);
    auto *test = new QPushButton(tr("Test"), left);
    remove->setEnabled(false);
    test->setEnabled(false);
    buttons->addWidget(add);
    buttons->addWidget(remove);
    buttons->addWidget(test);
    leftLayout->addLayout(buttons);
    auto *testStatus = new QLabel(left);
    testStatus->setObjectName(QStringLiteral("aiProviderTestStatus"));
    testStatus->setWordWrap(true);
    leftLayout->addWidget(testStatus);

    auto *right = new QWidget(splitter);
    auto *form = new QFormLayout(right);
    auto *type = new QComboBox(right);
    type->setObjectName(QStringLiteral("aiProviderType"));
    type->addItem(tr("OpenAI / ChatGPT"), QStringLiteral("openai"));
    type->addItem(tr("Anthropic / Claude"), QStringLiteral("anthropic"));
    auto *url = new QLineEdit(right);
    url->setObjectName(QStringLiteral("aiProviderUrl"));
    url->setPlaceholderText(tr("Provider API endpoint"));
    auto *key = new QLineEdit(right);
    key->setObjectName(QStringLiteral("aiProviderKey"));
    key->setEchoMode(QLineEdit::Password);
    auto *model = new QLineEdit(right);
    model->setObjectName(QStringLiteral("aiProviderModel"));
    auto *maxTokens = new QSpinBox(right);
    maxTokens->setObjectName(QStringLiteral("aiProviderMaxTokens"));
    maxTokens->setRange(256, 131072);
    maxTokens->setSingleStep(256);
    form->addRow(tr("Provider"), type);
    form->addRow(tr("URL"), url);
    form->addRow(tr("API key"), key);
    form->addRow(tr("Model"), model);
    form->addRow(tr("Maximum tokens"), maxTokens);
    auto *hint = new QLabel(tr("API keys are stored in QSettings. Local keys are stored unencrypted and are less secure; system settings are shared by the installation."), right);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color: #a15c00"));
    form->addRow(QString(), hint);
    splitter->addWidget(left);
    splitter->addWidget(right);
    splitter->setStretchFactor(1, 1);
    root->addWidget(splitter, 1);

    struct SettingsState {
        QVector<GoPrAiProviderConfig> configs;
        GoPrAiKeySource source = GoPrAiKeySource::LocalSettings;
    };
    const auto state = QSharedPointer<SettingsState>::create();

    auto reload = [this, state, scope, list, remove, test, right]() {
        state->source = static_cast<GoPrAiKeySource>(scope->currentData().toInt());
        state->configs = goPrAiProviderConfigs(state->source);
        list->clear();
        for (const auto &config : state->configs) {
            const QString label = (config.provider == QStringLiteral("anthropic"))
                ? tr("Anthropic / Claude") : tr("OpenAI / ChatGPT");
            auto *item = new QListWidgetItem(label, list);
            item->setData(Qt::UserRole, config.id);
        }
        const bool has = !state->configs.isEmpty();
        remove->setEnabled(has && list->currentRow() >= 0);
        test->setEnabled(has && list->currentRow() >= 0);
        right->setEnabled(has && list->currentRow() >= 0);
        if (has)
            list->setCurrentRow(0);
    };
    auto saveCurrent = [state, list, type, url, key, model, maxTokens]() {
        const int row = list->currentRow();
        if (row < 0 || row >= state->configs.size())
            return;
        auto &config = state->configs[row];
        config.provider = type->currentData().toString();
        config.url = url->text().trimmed();
        config.apiKey = key->text();
        config.model = model->text().trimmed();
        config.maxTokens = maxTokens->value();
        saveGoPrAiProviderConfigs(state->source, state->configs);
        list->item(row)->setText(config.provider == QStringLiteral("anthropic")
                                 ? tr("Anthropic / Claude") : tr("OpenAI / ChatGPT"));
    };
    auto showCurrent = [state, list, right, remove, test, type, url, key, model, maxTokens]() {
        const int row = list->currentRow();
        const bool has = row >= 0 && row < state->configs.size();
        right->setEnabled(has);
        remove->setEnabled(has);
        test->setEnabled(has);
        if (!has)
            return;
        const auto &config = state->configs[row];
        const QSignalBlocker b1(type), b2(url), b3(key), b4(model), b5(maxTokens);
        type->setCurrentIndex(type->findData(config.provider));
        url->setText(config.url);
        key->setText(config.apiKey);
        model->setText(config.model);
        maxTokens->setValue(config.maxTokens > 0 ? config.maxTokens : 8192);
    };
    connect(scope, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [saveCurrent, reload]() {
        saveCurrent();
        reload();
    });
    connect(list, &QListWidget::currentRowChanged, this, [showCurrent](int) { showCurrent(); });
    connect(add, &QPushButton::clicked, this, [this, state, list, reload, showCurrent]() {
        bool ok = false;
        const QString selected = QInputDialog::getItem(this, tr("Add AI provider"),
            tr("Provider type:"), {tr("OpenAI / ChatGPT"), tr("Anthropic / Claude")}, 0, false, &ok);
        if (!ok)
            return;
        GoPrAiProviderConfig config;
        config.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        config.provider = selected.startsWith(tr("Anthropic")) ? QStringLiteral("anthropic")
                                                                : QStringLiteral("openai");
        config.url = config.provider == QStringLiteral("anthropic")
            ? QStringLiteral("https://api.anthropic.com/v1/messages")
            : QStringLiteral("https://api.openai.com/v1/chat/completions");
        config.model = config.provider == QStringLiteral("anthropic")
            ? QStringLiteral("claude-3-5-sonnet-latest") : QStringLiteral("gpt-4o-mini");
        state->configs.push_back(config);
        saveGoPrAiProviderConfigs(state->source, state->configs);
        reload();
        list->setCurrentRow(list->count() - 1);
        showCurrent();
    });
    connect(remove, &QPushButton::clicked, this, [state, list, reload]() {
        const int row = list->currentRow();
        if (row < 0 || row >= state->configs.size())
            return;
        state->configs.removeAt(row);
        saveGoPrAiProviderConfigs(state->source, state->configs);
        reload();
    });
    connect(test, &QPushButton::clicked, this,
            [this, state, list, test, testStatus, saveCurrent]() {
        saveCurrent();
        const int row = list->currentRow();
        if (row < 0 || row >= state->configs.size()) {
            testStatus->setText(tr("Select a provider first."));
            return;
        }
        const GoPrAiProviderConfig config = state->configs.at(row);
        if (config.apiKey.trimmed().isEmpty()) {
            testStatus->setText(tr("Enter an API key before testing the provider."));
            return;
        }
        std::unique_ptr<GoPrAiProvider> owned =
            GoPrAiProviderFactory::create(config, this);
        if (!owned) {
            testStatus->setText(tr("The provider configuration is incomplete or unsupported."));
            return;
        }
        auto *provider = owned.release();
        test->setEnabled(false);
        testStatus->setText(tr("Testing %1…").arg(provider->displayName()));
        connect(provider, &GoPrAiProvider::finished, this,
                [provider, test, testStatus](const GoPrAiResult &result) {
            provider->deleteLater();
            test->setEnabled(true);
            testStatus->setText(result.ok
                ? QObject::tr("Connection and API key are valid.")
                : QObject::tr("Test failed: %1").arg(result.error));
        });
        GoPrAiRequest request;
        request.instruction = QStringLiteral(
            "Return the input Gorilla Presenter JSON unchanged. This is a connection test.");
        request.presentation = QJsonObject{
            {QStringLiteral("settings"), QJsonObject{{QStringLiteral("size"), QStringLiteral("1280x720")}}},
            {QStringLiteral("slides"), QJsonArray{QJsonObject{{QStringLiteral("html"),
                QStringLiteral("<h1>Connection test</h1>")}}}}};
        provider->edit(request);
    });
    connect(type, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [saveCurrent](int) { saveCurrent(); });
    connect(url, &QLineEdit::editingFinished, this, [saveCurrent]() { saveCurrent(); });
    connect(key, &QLineEdit::editingFinished, this, [saveCurrent]() { saveCurrent(); });
    connect(model, &QLineEdit::editingFinished, this, [saveCurrent]() { saveCurrent(); });
    connect(maxTokens, QOverload<int>::of(&QSpinBox::valueChanged), this, [saveCurrent](int) { saveCurrent(); });
    reload();
}
