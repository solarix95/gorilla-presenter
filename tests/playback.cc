#include "goprabstractrenderer.h"
#include "goprfilesource.h"
#include "goprbreakprofile.h"
#include "gopreditordeck.h"
#include "goprplayer.h"
#include "goprstandardrenderer.h"
#include "gopraiprovider.h"
#include <QGuiApplication>
#include <QDebug>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QSettings>

class RecordingRenderer : public GoPrAbstractRenderer
{
public:
    QImage render(const GoPrPresentation &presentation, int index) override
    {
        deck = &presentation;
        slide = index;
        return {};
    }

    const GoPrPresentation *deck = nullptr;
    int slide = -1;
};

// Keep checks active in release builds as well.
#define CHECK(condition) do { \
    if (!(condition)) { \
        qCritical() << "Failure on line" << __LINE__ << #condition; \
        return 1; \
    } \
} while (false)

namespace {
GoPrAiResult mockProviderResult(const GoPrAiProviderConfig &config, const QByteArray &response)
{
    QTcpServer server;
    if (!server.listen(QHostAddress::LocalHost))
        return {false, {}, server.errorString()};
    GoPrAiProviderConfig local = config;
    local.url = QStringLiteral("http://127.0.0.1:%1/endpoint").arg(server.serverPort());
    std::unique_ptr<GoPrAiProvider> provider = GoPrAiProviderFactory::create(local);
    if (!provider)
        return {false, {}, QStringLiteral("Could not create mock provider")};

    bool replied = false;
    QObject::connect(&server, &QTcpServer::newConnection, &server, [&]() {
        while (server.hasPendingConnections()) {
            auto *socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket, &response, &replied]() {
                if (replied)
                    return;
                socket->readAll();
                const QByteArray header = QByteArray("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n")
                    + QByteArray("Content-Length: ") + QByteArray::number(response.size())
                    + QByteArray("\r\nConnection: close\r\n\r\n");
                socket->write(header + response);
                socket->disconnectFromHost();
                replied = true;
            });
        }
    });

    GoPrAiResult result;
    bool finished = false;
    QEventLoop loop;
    QObject::connect(provider.get(), &GoPrAiProvider::finished, &loop, [&](const GoPrAiResult &value) {
        result = value;
        finished = true;
        loop.quit();
    });
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    provider->edit({QStringLiteral("Keep this deck unchanged"),
                    QJsonObject{{QStringLiteral("settings"), QJsonObject()},
                                {QStringLiteral("slides"), QJsonArray{QJsonObject{{QStringLiteral("html"), "x"}}}}}});
    loop.exec();
    if (!finished)
        result.error = QStringLiteral("Mock provider timed out");
    return result;
}
}

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);
    QTemporaryDir dir;
    CHECK(dir.isValid());

    // The explicit source selection must resolve the provider-list schema
    // used by the Settings page, without falling back to the other scope.
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope,
                       dir.filePath("user-settings"));
    QSettings::setPath(QSettings::NativeFormat, QSettings::SystemScope,
                       dir.filePath("system-settings"));
    GoPrAiProviderConfig localConfig;
    localConfig.id = QStringLiteral("local-test");
    localConfig.provider = QStringLiteral("openai");
    localConfig.apiKey = QStringLiteral("local-secret");
    saveGoPrAiProviderConfigs(GoPrAiKeySource::LocalSettings, {localConfig});
    GoPrAiProviderConfig systemConfig = localConfig;
    systemConfig.id = QStringLiteral("system-test");
    systemConfig.apiKey = QStringLiteral("system-secret");
    saveGoPrAiProviderConfigs(GoPrAiKeySource::SystemSettings, {systemConfig});
    const auto localProvider = GoPrAiProviderFactory::create(QStringLiteral("local-test"),
                                                             GoPrAiKeySource::LocalSettings);
    const auto systemProvider = GoPrAiProviderFactory::create(QStringLiteral("system-test"),
                                                              GoPrAiKeySource::SystemSettings);
    CHECK(localProvider && systemProvider);
    CHECK(!GoPrAiProviderFactory::create(QStringLiteral("system-test"),
                                         GoPrAiKeySource::LocalSettings));

    QFile html(dir.filePath("example.html"));
    CHECK(html.open(QIODevice::WriteOnly));
    CHECK(html.write("local") == 5);
    html.close();

    QFile json(dir.filePath("first.json"));
    CHECK(json.open(QIODevice::WriteOnly));
    CHECK(json.write(R"({"settings":{},"slides":[{"html":"example.html"},{}]})") > 0);
    json.close();
    GoPrPresentation first(new GoPrFileSource(json.fileName()));
    first.init();
    CHECK(first.slideCount() == 2);
    CHECK(first.resourceContent("example.html", false) == "local");
    CHECK(first.resourceContent("missing.html", false).isEmpty());

    QImage topic(16, 16, QImage::Format_RGB32);
    topic.fill(Qt::blue);
    CHECK(topic.save(dir.filePath("topic.png")));
    auto company = GoPrBreakProfile::newLogo();
    company.insert("front", "company.png");
    company.insert("back", "default.png");
    const QJsonArray base{company, company};
    GoPrBreakProfile::Overlay profile{base, Qt::black};
    GoPrPresentation training;
    CHECK(training.fromJson(R"({"settings":{"break-screen":{"logos":[{"back":"topic.png"}]}},
                                  "slides":[{}]})"));
    profile.apply(QJsonObject::fromVariantMap(training.attribute("break-screen", QVariant()).toMap()),
                  json.fileName());
    CHECK(!profile.invalid && profile.background == Qt::black);
    auto expected = company;
    expected.insert("back", dir.filePath("topic.png"));
    CHECK(profile.logos.at(0).toObject() == expected);
    CHECK(profile.logos.at(1).toObject() == company && base.at(0).toObject() == company);
    GoPrBreakProfile::Overlay fallback{base, Qt::black};
    fallback.apply({{"background", "#123456"}, {"logos", QJsonArray{
        QJsonObject{{"back", "missing.png"}, {"scale", 0}}, QJsonObject{{"spin", "1,0,0"}}}}},
        json.fileName());
    CHECK(fallback.invalid && fallback.background == QColor("#123456"));
    CHECK(fallback.logos.at(0).toObject() == company);
    CHECK(fallback.logos.at(1).toObject().value("spin").toString() == "1,0,0");

    GoPrPresentation reveal;
    CHECK(!reveal.fromJson(R"({"settings":{},"slides":[{"reveal":"text"}]})"));
    CHECK(!reveal.fromJson(R"({"settings":{},"slides":[{"reveal":[1]}]})"));
    CHECK(reveal.fromJson(R"({"settings":{"advance-ms":500},"slides":[
        {"markdown":"# Title","notes":"Hint","reveal":["First","Second"],
         "images":[{"src":"image.png","x":0.75,"y":0.5,"width":0.25}]},{"advance-ms":0}]})"));
    CHECK(reveal.slideCount() == 4);
    for (int step = 0; step < 3; ++step) {
        CHECK(reveal.slideString(step, "_visibleFragments").toInt() == step);
        CHECK(reveal.slideString(step, "notes") == "Hint");
        CHECK(reveal.slideString(step, "markdown") == "# Title");
        const auto images = reveal.slideString(step, "images").toList();
        CHECK(images.size() == 1);
        CHECK(images.first().toMap().value("x").toDouble() == 0.75);
        CHECK(reveal.slideString(step, "advance-ms").toInt() == 500);
    }
    CHECK(reveal.slideString(3, "images").toList().isEmpty());
    CHECK(reveal.slideString(3, "advance-ms").toInt() == 0);

    GoPrPresentation second;
    CHECK(!second.fromJson("{"));
    CHECK(!second.lastError().isEmpty());
    CHECK(!second.fromJson(R"({"settings":{},"slides":[]})"));
    CHECK(!second.fromJson(R"({"settings":{},"slides":[1]})"));
    CHECK(second.fromJson(R"({"settings":{},"slides":[{}],
        "resources":[{"name":"example.html","content":"embedded"}]})"));
    CHECK(second.lastError().isEmpty());
    CHECK(second.resourceContent("example.html", false) == "embedded");

    // Editor operations use source slides, not expanded reveal positions.
    // Unknown top-level data and existing resources must survive every edit.
    GoPrEditorDeck editorDeck;
    CHECK(!editorDeck.load(R"({"settings":{},"slides":[{"reveal":"bad"}]})"));
    CHECK(!editorDeck.load(R"({"settings":{},"slides":[{"reveal":[1]}]})"));
    CHECK(editorDeck.load(R"({"settings":{"custom":7},"slides":[
        {"html":"one","reveal":["a","b"]},{"html":"two"}],
        "resources":[{"name":"old","content":"data"}],"extension":{"keep":true}})"));
    CHECK(!editorDeck.isDirty() && editorDeck.slideCount() == 2);
    int editorStep = -1;
    CHECK(editorDeck.sourceSlideForPlayback(0, &editorStep) == 0 && editorStep == 0);
    CHECK(editorDeck.sourceSlideForPlayback(2, &editorStep) == 0 && editorStep == 2);
    CHECK(editorDeck.sourceSlideForPlayback(3, &editorStep) == 1 && editorStep == 0);
    CHECK(editorDeck.sourceSlideForPlayback(4) == -1);
    CHECK(!editorDeck.moveSlide(-1, 0) && !editorDeck.moveSlide(0, 9));
    CHECK(!editorDeck.setSlide(9, {}));
    CHECK(editorDeck.duplicateSlide(9) == -1);
    CHECK(editorDeck.duplicateSlide(0) == 1);
    CHECK(editorDeck.slide(1).value("reveal").toArray().size() == 2);
    CHECK(editorDeck.moveSlide(1, 2));
    CHECK(editorDeck.slide(2).value("html") == "one");
    CHECK(editorDeck.removeSlide(0) && editorDeck.slideCount() == 2);
    CHECK(editorDeck.addSlide(0, QJsonObject{{"markdown", "# New"}}) == 1);
    editorDeck.addResource("new", "encoded");
    editorDeck.setBreakOverride(QJsonObject{{"background", "#123456"},
        {"logos", QJsonArray{QJsonObject{{"back", "topic.png"}}}}});
    CHECK(editorDeck.isDirty());
    const QJsonObject edited = editorDeck.snapshot();
    CHECK(edited.value("extension").toObject().value("keep").toBool());
    CHECK(edited.value("resources").toArray().size() == 2);
    CHECK(edited.value("settings").toObject().value("custom").toInt() == 7);
    CHECK(editorDeck.breakOverride().value("background") == "#123456");
    const QString copyPath = dir.filePath("copy.json");
    CHECK(editorDeck.save(copyPath, false));
    CHECK(editorDeck.isDirty());
    CHECK(!editorDeck.save(dir.path()));
    CHECK(editorDeck.isDirty());
    editorDeck.setBreakOverride({});
    CHECK(!editorDeck.settings().contains("break-screen"));
    while (editorDeck.slideCount() > 1)
        CHECK(editorDeck.removeSlide(0));
    CHECK(!editorDeck.removeSlide(0));
    const QString editedPath = dir.filePath("edited.json");
    CHECK(editorDeck.save(editedPath));
    CHECK(!editorDeck.isDirty());
    QFile editedFile(editedPath);
    CHECK(editedFile.open(QIODevice::ReadOnly));
    GoPrEditorDeck roundTrip;
    CHECK(roundTrip.load(editedFile.readAll()));
    CHECK(roundTrip.snapshot() == editorDeck.snapshot());
    GoPrPresentation managed;
    CHECK(managed.fromJson(editorDeck.json()));
    CHECK(managed.slideCount() == 1 + editorDeck.slide(0).value("reveal").toArray().size());

    GoPrPresentation numbered;
    CHECK(numbered.fromJson(R"({"settings":{"size":"320x180"},"slides":[
        {"html":"<h1>Numbered</h1>"},{"html":"<h1>Second</h1>"}]})"));
    GoPrStandardRenderer standard;
    const QImage plain = standard.render(numbered, 0);
    CHECK(numbered.fromJson(R"({"settings":{"size":"320x180","slide-numbering":true,
        "slide-number-format":"%1 / %2"},"slides":[
        {"html":"<h1>Numbered</h1>"},{"html":"<h1>Second</h1>"}]})"));
    CHECK(standard.render(numbered, 0) != plain);
    GoPrPresentation mastered;
    CHECK(mastered.fromJson(R"({"settings":{"size":"320x180"},
        "masters":{"corporate":{"htmlstyle":"h1 { color: #123456; }",
            "footer":"Company"}},"slides":[
        {"master":"corporate","html":"<h1>Mastered</h1>"}]} )"));
    CHECK(mastered.slideString(0, "footer") == "Company");
    CHECK(mastered.slideString(0, "htmlstyle").toString().contains("#123456"));
    CHECK(!mastered.fromJson(R"({"settings":{},"masters":{},"slides":[
        {"master":"missing","html":"x"}]})"));
    CHECK(numbered.fromJson(R"({"settings":{"size":"320x180","header":"Lab report",
        "footer":"Confidential"},"slides":[{"html":"<h1>Header</h1>"}]})"));
    CHECK(standard.render(numbered, 0) != plain);

    RecordingRenderer renderer;
    GoPrPlayer player;
    player.setRenderer(&renderer);
    player.addPresentation(&first);
    player.addPresentation(&second);
    CHECK(renderer.deck == &first && renderer.slide == 0);
    player.prevSlide();
    CHECK(first.currentSlide() == 0);
    player.nextSlide();
    CHECK(renderer.slide == 1);
    player.nextPresentation();
    CHECK(renderer.deck == &second && renderer.slide == 0);
    player.prevPresentation();
    CHECK(renderer.deck == &first && renderer.slide == 1);
    CHECK(!first.fromJson("{"));
    CHECK(first.currentSlide() == 1 && first.slideCount() == 2);
    CHECK(first.fromJson(R"({"settings":{},"slides":[{"markdown":"# Updated"}]})"));
    CHECK(first.currentSlide() == 0 && renderer.slide == 0);
    CHECK(first.slideString(0, "markdown") == "# Updated");
    CHECK(!player.setCurrent(player.count()));
    CHECK(player.current() == 0);

    const QByteArray validDeck = R"({"settings":{},"slides":[{"html":"<h1>AI</h1>"}]})";
    GoPrAiProviderConfig openAi;
    openAi.id = QStringLiteral("mock-openai");
    openAi.provider = QStringLiteral("openai");
    openAi.apiKey = QStringLiteral("test-key");
    // The provider expects text content; construct the JSON string with escaping via Qt.
    const QByteArray escapedDeck = QString::fromUtf8(validDeck).replace('\\', "\\\\")
        .replace('"', "\\\"").toUtf8();
    const auto openAiResult = mockProviderResult(openAi,
        QByteArray("{\"choices\":[{\"message\":{\"content\":\"") + escapedDeck
        + QByteArray("\"}}]}"));
    CHECK(openAiResult.ok && openAiResult.presentation == QJsonDocument::fromJson(validDeck).object());

    GoPrAiProviderConfig anthropic = openAi;
    anthropic.id = QStringLiteral("mock-anthropic");
    anthropic.provider = QStringLiteral("anthropic");
    const auto anthropicResult = mockProviderResult(anthropic,
        QByteArray("{\"content\":[{\"type\":\"text\",\"text\":\"") + escapedDeck
        + QByteArray("\"}]}"));
    CHECK(anthropicResult.ok && anthropicResult.presentation == QJsonDocument::fromJson(validDeck).object());

    const auto invalidResult = mockProviderResult(openAi,
        QByteArray("{\"choices\":[{\"message\":{\"content\":\"not JSON\"}}]}"));
    CHECK(!invalidResult.ok && invalidResult.error.contains(QStringLiteral("invalid JSON")));
    return 0;
}
