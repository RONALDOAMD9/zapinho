#include "app.h"
#include "calls.h"
#include "chatactions.h"
#include "replypopup.h"
#include "webpage.h"
#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QShortcut>
#include <QStandardPaths>
#include <QTimer>
#include <QWebEngineDownloadRequest>
#include <QWebEngineFullScreenRequest>
#include <QWebEngineNotification>
#include <QWebEnginePermission>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <QWindow>

App::App(const QUrl &home, bool testing)
    : m_settings(QStringLiteral("zapinho"), testing ? QStringLiteral("teste") : QStringLiteral("zapinho"))
    , m_testing(testing)
{
    setWindowTitle(QStringLiteral("Zapinho"));
    resize(1100, 760);
    restoreGeometry(m_settings.value("geometry").toByteArray());

    // Perfil com nome = sessão gravada em disco; o QR code só é lido uma vez.
    m_profile = testing ? new QWebEngineProfile(this) : new QWebEngineProfile(QStringLiteral("zapinho"), this);
    // O WhatsApp Web recusa navegadores que não reconhece.
    m_profile->setHttpUserAgent(m_profile->httpUserAgent().remove(
        QRegularExpression(QStringLiteral("QtWebEngine/\\S+ ?"))));
    m_profile->setHttpAcceptLanguage(QLocale::system().bcp47Name() + QStringLiteral(",en;q=0.5"));
    m_profile->setNotificationPresenter([this](auto n) { present(std::move(n)); });
    connect(m_profile, &QWebEngineProfile::downloadRequested, this, &App::onDownload);

    // Já concedida, para o WhatsApp não pedir que você ative as notificações.
    m_profile->queryPermission(home, QWebEnginePermission::PermissionType::Notifications).grant();

    m_page = new WebPage(m_profile, home, &m_settings, this);
    auto *s = m_page->settings();
    s->setAttribute(QWebEngineSettings::FullScreenSupportEnabled, true);
    s->setAttribute(QWebEngineSettings::JavascriptCanAccessClipboard, true);
    s->setAttribute(QWebEngineSettings::JavascriptCanPaste, true);
    s->setAttribute(QWebEngineSettings::PlaybackRequiresUserGesture, false);
    m_view = new QWebEngineView(m_page, this);
    setCentralWidget(m_view);

    m_actions = new ChatActions(m_page, [this] { return isVisible() && !isMinimized(); }, this);
    m_calls = new Calls(m_page, &m_notifier, {
        .windowVisible = [this] { return isVisible() && !isMinimized(); },
        .windowActive = [this] { return isVisible() && !isMinimized() && isActiveWindow(); },
        .silent = [this] { return m_settings.value("silent", false).toBool(); },
        .pageBusy = [this] { return m_actions->busy(); },
        .showWindow = [this] { Show(); },
        .lendView = [this]() -> QWidget * {
            takeCentralWidget();
            auto *back = new QPushButton(tr("A chamada está na janelinha. Clique para trazê-la para cá."));
            back->setFlat(true);
            connect(back, &QPushButton::clicked, this, [this] { m_calls->bringBack(); });
            setCentralWidget(back);
            return m_view;
        },
        .returnView = [this] {
            setCentralWidget(m_view); // apaga o aviso
            m_view->show();
        }}, this);

    connect(m_page, &QWebEnginePage::fullScreenRequested, this, [this](QWebEngineFullScreenRequest r) {
        r.accept();
        r.toggleOn() ? showFullScreen() : showNormal();
    });
    connect(m_page, &QWebEnginePage::titleChanged, this, [this](const QString &t) {
        static const QRegularExpression re(QStringLiteral("^\\((\\d+)\\+?\\)"));
        const auto m = re.match(t);
        setUnread(m.hasMatch() ? m.captured(1).toInt() : 0);
    });
    // Sem rede (comum logo após o login) ou se o renderizador cair: tenta de novo.
    connect(m_page, &QWebEnginePage::loadFinished, this, [this, home](bool ok) {
        if (!ok)
            QTimer::singleShot(10000, m_page, [this, home] { m_page->load(home); });
    });
    connect(m_page, &QWebEnginePage::renderProcessTerminated, this,
            [this, home](QWebEnginePage::RenderProcessTerminationStatus status) {
        if (status != QWebEnginePage::NormalTerminationStatus)
            QTimer::singleShot(2000, m_page, [this, home] { m_page->load(home); });
    });

    connect(new QShortcut(QKeySequence(QStringLiteral("Ctrl+Q")), this), &QShortcut::activated, this, &App::Quit);
    connect(new QShortcut(QKeySequence(QStringLiteral("Ctrl+R")), this), &QShortcut::activated, m_page,
            [this] { m_page->triggerAction(QWebEnginePage::Reload); });

    buildTray();
    setUnread(0);
    m_page->load(home);
}

App::~App()
{
    m_profile->setNotificationPresenter(nullptr);
    delete m_calls;
    delete m_view; // a página precisa morrer antes do perfil
    delete m_page;
}

void App::buildTray()
{
    auto *menu = new QMenu(this);
    menu->addAction(tr("Abrir / ocultar"), this, &App::Toggle);
    menu->addSeparator();
    QAction *dnd = menu->addAction(tr("Silenciar notificações"));
    dnd->setCheckable(true);
    dnd->setChecked(m_settings.value("silent", false).toBool());
    connect(dnd, &QAction::toggled, this, [this](bool on) { m_settings.setValue("silent", on); });
    QAction *autostart = menu->addAction(tr("Iniciar com o sistema"));
    autostart->setCheckable(true);
    autostart->setChecked(QFile::exists(autostartPath()));
    connect(autostart, &QAction::toggled, this, &App::setAutostart);
    menu->addAction(tr("Esquecer permissão de microfone e câmera"), this, [this] { m_settings.remove("allow"); });
    menu->addSeparator();
    menu->addAction(tr("Sair"), this, &App::Quit);
    m_tray.setContextMenu(menu);
    connect(&m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
        if (r == QSystemTrayIcon::Trigger)
            Toggle();
    });
}

void App::setUnread(int n)
{
    if (n == m_unread)
        return;
    m_unread = n;
    const QIcon base(QStringLiteral(":/data/zapinho.svg"));
    QIcon icon;
    for (int size : {22, 32, 48, 64}) {
        QPixmap pm = base.pixmap(QSize(size, size), 1.0);
        if (n > 0) {
            QPainter p(&pm);
            p.setRenderHint(QPainter::Antialiasing);
            const qreal d = size * 0.62;
            const QRectF r(size - d, size - d, d, d);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(0xd9, 0x2d, 0x20));
            p.drawEllipse(r);
            QFont f = font();
            f.setBold(true);
            f.setPixelSize(int(d * (n > 9 ? 0.58 : 0.78)));
            p.setFont(f);
            p.setPen(Qt::white);
            p.drawText(r, Qt::AlignCenter, n > 99 ? QStringLiteral("99") : QString::number(n));
        }
        icon.addPixmap(pm);
    }
    m_tray.setIcon(icon);
    m_tray.setToolTip(n > 0 ? tr("Zapinho: %n conversa(s) não lida(s)", nullptr, n) : QStringLiteral("Zapinho"));
    m_tray.show();
}

void App::Show()
{
    if (isMinimized())
        showNormal();
    else
        show();
    raise();
    activateWindow();
    m_view->setFocus();
    // Muitos ambientes Wayland ignoram o pedido de foco de uma janela já aberta em outro lugar.
    // Reabri-la a traz para onde você está.
    QTimer::singleShot(250, this, [this] {
        if (m_quitting || !isVisible() || isActiveWindow() || !QGuiApplication::platformName().startsWith("wayland"))
            return;
        hide();
        show();
        activateWindow();
        m_view->setFocus();
    });
}

void App::Toggle()
{
    if (isVisible() && !isMinimized())
        close();
    else
        Show();
}

void App::Quit()
{
    m_quitting = true;
    m_settings.setValue("geometry", saveGeometry());
    m_tray.hide();
    qApp->quit();
}

QString App::TestCallBar(const QString &button)
{
    QWidget *bar = m_calls->bar();
    if (m_calls->mini()->isVisible())
        bar = m_calls->mini();
    if (!m_testing || !bar->isVisible())
        return {};
    QStringList labels;
    for (auto *b : bar->findChildren<QPushButton *>()) {
        labels << b->text();
        if (b->text() == button)
            QTimer::singleShot(0, b, &QPushButton::click);
    }
    return labels.join('|');
}

bool App::TestType(const QString &text)
{
    if (!m_testing || !m_popup)
        return false;
    QLineEdit *in = m_popup->input(); // Enter e Esc podem destruir a caixa
    const QPointer<QLineEdit> guard(in);
    for (const QChar c : text) {
        if (!guard)
            break;
        const int key = c == u'\n' ? Qt::Key_Return : c == u'\x1b' ? Qt::Key_Escape : 0;
        QKeyEvent e(QEvent::KeyPress, key, Qt::NoModifier, QString(c));
        QApplication::sendEvent(in, &e);
    }
    return true;
}

void App::closeEvent(QCloseEvent *e)
{
    if (m_quitting)
        return e->accept();
    e->ignore();
    m_settings.setValue("geometry", saveGeometry());
    if (!QSystemTrayIcon::isSystemTrayAvailable())
        return showMinimized(); // sem bandeja não haveria como voltar
    hide();
    if (!m_settings.value("trayHintShown", false).toBool()) {
        m_settings.setValue("trayHintShown", true);
        m_notifier.show({.title = QStringLiteral("Zapinho"),
                         .body = tr("Continuo na bandeja recebendo mensagens. Para fechar de vez, use Sair no menu do ícone."),
                         .image = {}, .canReply = false, .actions = {},
                         .onAction = [this](const QString &) { Show(); }, .onReply = {}});
    }
}

void App::present(std::unique_ptr<QWebEngineNotification> web)
{
    if (m_settings.value("silent", false).toBool())
        return;
    const std::shared_ptr<QWebEngineNotification> n(std::move(web));
    if (Calls::isCallText(n->message()))
        return m_calls->absorb(n->icon(), [this, n] { presentMessage(n); });
    presentMessage(n);
}

void App::presentMessage(const std::shared_ptr<QWebEngineNotification> &n)
{
    const QString chat = n->title();
    const auto open = [n] { n->click(); }; // é o próprio WhatsApp que abre a conversa certa

    Notice notice;
    notice.title = chat;
    const QString message = notice.body = n->message();
    const QImage photo = notice.image = n->icon();
    notice.canReply = true;
    notice.actions = {{QStringLiteral("read"), tr("Marcar como lida")}};
    const std::function<void(const QString &)> reply = [=, this](const QString &text) {
        closeChatNotices(chat);
        m_actions->enqueue({chat, open, text, [=, this](bool ok, const QString &error) {
            if (ok)
                return;
            // O texto volta na notificação, para não se perder.
            m_notifier.show({.title = tr("Resposta não confirmada: %1").arg(chat),
                             .body = tr("Motivo: %1.\nSua mensagem: %2").arg(error, text),
                             .image = {}, .canReply = false, .actions = {},
                             .onAction = [=, this](const QString &) { Show(); open(); }, .onReply = {}});
        }});
    };
    notice.onReply = reply;
    notice.onAction = [=, this](const QString &action) {
        if (action == QLatin1String("quick-reply")) {
            m_popup = new ReplyPopup(chat, message, photo, reply);
            m_popup->present();
            return;
        }
        closeChatNotices(chat);
        if (action == QLatin1String("read")) {
            m_actions->enqueue({chat, open, std::nullopt, [](bool ok, const QString &e) {
                if (!ok)
                    qWarning("Não marcou como lida: %s", qPrintable(e));
            }});
        } else {
            Show();
            open();
        }
    };

    const quint64 key = m_notifier.show(std::move(notice));
    m_byChat.insert(chat, key);
    // Lida no celular: o WhatsApp fecha a notificação e nós também.
    connect(n.get(), &QWebEngineNotification::closed, this, [=, this] {
        m_byChat.remove(chat, key);
        m_notifier.close(key);
    }, Qt::QueuedConnection);
    n->show();
}

void App::closeChatNotices(const QString &chat)
{
    for (const quint64 key : m_byChat.values(chat))
        m_notifier.close(key);
    m_byChat.remove(chat);
}

void App::onDownload(QWebEngineDownloadRequest *d)
{
    d->accept(); // pasta Downloads, sem sobrescrever arquivos existentes
    connect(d, &QWebEngineDownloadRequest::stateChanged, this, [=, this](auto state) {
        const bool ok = state == QWebEngineDownloadRequest::DownloadCompleted;
        if (!ok && state != QWebEngineDownloadRequest::DownloadInterrupted)
            return;
        const QString dir = d->downloadDirectory(), file = QDir(dir).filePath(d->downloadFileName());
        Notice n;
        n.title = ok ? tr("Download concluído") : tr("Falha no download");
        n.body = d->downloadFileName();
        if (ok) {
            n.actions = {{QStringLiteral("folder"), tr("Abrir pasta")}};
            n.onAction = [=](const QString &a) {
                QDesktopServices::openUrl(QUrl::fromLocalFile(a == QLatin1String("folder") ? dir : file));
            };
        }
        m_notifier.show(std::move(n));
    });
}

QString App::autostartPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
        + QStringLiteral("/autostart/zapinho.desktop");
}

void App::setAutostart(bool on)
{
    const QString path = autostartPath();
    if (!on) {
        QFile::remove(path);
        return;
    }
    QDir().mkpath(QFileInfo(path).path());
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QStringLiteral("[Desktop Entry]\nType=Application\nName=Zapinho\nIcon=zapinho\n"
                               "Exec=\"%1\" --minimized\n").arg(QCoreApplication::applicationFilePath()).toUtf8());
        f.commit();
    }
}
