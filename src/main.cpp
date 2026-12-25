#include "app.h"
#include <QApplication>
#include <QCommandLineParser>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QLibraryInfo>
#include <QTranslator>

int main(int argc, char **argv)
{
    // Na bandeja os temporizadores seriam desacelerados e as mensagens atrasariam.
    const QByteArray flags = qgetenv("QTWEBENGINE_CHROMIUM_FLAGS");
    // Chamadas: o WhatsApp Web exige isolamento de origem (SharedArrayBuffer) e
    // RTCRtpScriptTransform, que este Chromium tem mas deixa desligados.
    qputenv("QTWEBENGINE_CHROMIUM_FLAGS", flags + " --disable-background-timer-throttling"
            " --disable-renderer-backgrounding --disable-backgrounding-occluded-windows"
            " --enable-features=SharedArrayBuffer --enable-blink-features=RTCRtpScriptTransform");

    QApplication app(argc, argv);
    app.setApplicationName("zapinho");
    app.setApplicationVersion(ZAPINHO_VERSION);
    app.setDesktopFileName("zapinho");
    app.setWindowIcon(QIcon(":/data/zapinho.svg"));
    app.setQuitOnLastWindowClosed(false);
    // Botões padrão (Fechar, Sim, Não). Os textos do app são só em português, então eles também.
    QTranslator qtTexts;
    if (qtTexts.load("qtbase_pt_BR", QLibraryInfo::path(QLibraryInfo::TranslationsPath)))
        app.installTranslator(&qtTexts);

    QCommandLineParser cli;
    cli.setApplicationDescription(QObject::tr("WhatsApp com bandeja e respostas pela notificação"));
    cli.addHelpOption();
    cli.addVersionOption();
    const QCommandLineOption minimized("minimized", QObject::tr("Inicia só na bandeja"));
    const QCommandLineOption toggle("toggle", QObject::tr("Mostra ou oculta a janela (útil num atalho de teclado)"));
    QCommandLineOption testUrl("test-url", "Testes", "url");
    testUrl.setFlags(QCommandLineOption::HiddenFromHelp);
    cli.addOptions({minimized, toggle, testUrl});
    cli.process(app);

    QUrl home("https://web.whatsapp.com/");
    const bool testing = cli.isSet(testUrl);
    if (testing) {
        home = QUrl(cli.value(testUrl));
        if (home.host() != "127.0.0.1")
            qFatal("--test-url aceita apenas 127.0.0.1");
    }

    // Instância única: a segunda execução só avisa a primeira.
    auto bus = QDBusConnection::sessionBus();
    const QString service = "io.github.zapinho.App";
    if (!bus.registerService(service)) {
        if (!bus.isConnected())
            qFatal("Sem barramento D-Bus de sessão");
        if (!cli.isSet(minimized))
            bus.call(QDBusMessage::createMethodCall(service, "/", service, cli.isSet(toggle) ? "Toggle" : "Show"));
        return 0;
    }

    App window(home, testing);
    bus.registerObject("/", &window, QDBusConnection::ExportScriptableSlots);
    if (!cli.isSet(minimized))
        window.Show();
    return app.exec();
}
