#include "app.h"
#include "calls.h"
#include "chatactions.h"
#include "replypopup.h"
#include "updates.h"
#include "webpage.h"
#include <QApplication>
#include <QActionGroup>
#include <QCloseEvent>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QShortcut>
#include <QStandardPaths>
#include <QTimer>
#include <QWebEngineDownloadRequest>
#include <qtwebenginecoreglobal.h>
#include <QWebEngineFullScreenRequest>
#include <QWebEngineNotification>
#include <QWebEnginePermission>
#include <QWebEngineProfile>
#include <QWebEngineSettings>
#include <QWebEngineView>
#include <QWindow>

namespace {
const QString kProject = QStringLiteral("https://github.com/RONALDOAMD9/zapinho");
}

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
        .silent = [this] { return callsSilenced(); },
        .pageBusy = [this] { return m_actions->busy(); },
        .hidePrivate = [this](Notice &n) { hidePrivate(n); },
        .tick = [this](const CallState &c) {
            // Silenciado e na bandeja: sem sons, exceto de uma chamada permitida ou já atendida.
            const bool call = c.present && (!c.incoming || !callsSilenced());
            const bool quiet = muted() && !call && (!isVisible() || isMinimized());
            if (m_page->isAudioMuted() != quiet)
                m_page->setAudioMuted(quiet);
        },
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

    m_updates = new Updates(&m_settings, testing ? home.resolved(QUrl(QStringLiteral("/release")))
        : QUrl(QStringLiteral("https://api.github.com/repos/RONALDOAMD9/zapinho/releases/latest")),
        [this] { return !muted(); }, this);
    connect(m_updates, &Updates::found, this, [this](const QString &version) {
        const bool packaged = QCoreApplication::applicationFilePath().startsWith(QLatin1String("/usr/bin/"));
        Notice n;
        n.title = tr("Zapinho %1 disponível").arg(version);
        n.body = packaged ? tr("Atualize o sistema para instalar e depois reabra o Zapinho.")
                          : tr("Veja como atualizar na página do projeto.");
        n.actions = {{QStringLiteral("news"), tr("Ver novidades")}};
        n.onAction = [](const QString &) { QDesktopServices::openUrl(QUrl(kProject + "/releases/latest")); };
        m_notifier.show(std::move(n));
    });
    if (!testing) {
        m_updates->start();
        // O app mudou de lugar (do script para o pacote, por exemplo): acerta o início automático.
        QFile f(autostartPath());
        if (f.open(QIODevice::ReadOnly)) {
            static const QRegularExpression exec(QStringLiteral("^Exec=\"([^\"]+)\""), QRegularExpression::MultilineOption);
            const auto m = exec.match(QString::fromUtf8(f.readAll()));
            f.close();
            if (m.hasMatch() && !QFile::exists(m.captured(1)))
                setAutostart(true);
        }
    }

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
    m_muteMenu = menu->addMenu(QString());
    const auto inHours = [this](int h) { mute(QDateTime::currentSecsSinceEpoch() + h * 3600); };
    m_muteMenu->addAction(tr("Por 1 hora"), this, [=] { inHours(1); });
    m_muteMenu->addAction(tr("Por 8 horas"), this, [=] { inHours(8); });
    m_muteMenu->addAction(tr("Até as 8h da manhã"), this, [this] {
        QDateTime t(QDate::currentDate(), QTime(8, 0));
        if (t <= QDateTime::currentDateTime())
            t = QDateTime(QDate::currentDate().addDays(1), QTime(8, 0));
        mute(t.toSecsSinceEpoch());
    });
    m_muteMenu->addAction(tr("Até eu reativar"), this, [this] { mute(0); });
    m_unmute = m_muteMenu->addAction(tr("Reativar agora"), this, [this] { mute(-1); });
    m_muteMenu->addSeparator();
    QAction *calls = m_muteMenu->addAction(tr("Avisar de chamadas mesmo assim"));
    calls->setCheckable(true);
    calls->setChecked(m_settings.value("callsWhenMuted", true).toBool());
    connect(calls, &QAction::toggled, this, [this](bool on) { m_settings.setValue("callsWhenMuted", on); });

    QMenu *privacy = menu->addMenu(tr("Conteúdo das notificações"));
    auto *group = new QActionGroup(privacy);
    const QStringList levels{tr("Mostrar tudo"), tr("Só o nome"), tr("Ocultar nome e mensagem")};
    for (int i = 0; i < levels.size(); ++i) {
        QAction *a = privacy->addAction(levels[i]);
        a->setCheckable(true);
        a->setChecked(m_settings.value("privacy", ShowAll).toInt() == i);
        group->addAction(a);
        connect(a, &QAction::triggered, this, [this, i] { m_settings.setValue("privacy", i); });
    }
    menu->addSeparator();
    QAction *autostart = menu->addAction(tr("Iniciar com o sistema"));
    autostart->setCheckable(true);
    autostart->setChecked(QFile::exists(autostartPath()));
    connect(autostart, &QAction::toggled, this, &App::setAutostart);
    QAction *news = menu->addAction(tr("Avisar de nova versão"));
    news->setCheckable(true);
    news->setChecked(m_settings.value("updates/enabled", true).toBool());
    connect(news, &QAction::toggled, this, [this](bool on) { m_settings.setValue("updates/enabled", on); });
    menu->addAction(tr("Esquecer permissão de microfone e câmera"), this, [this] { m_settings.remove("allow"); });
    menu->addSeparator();
    menu->addAction(tr("Sobre o Zapinho"), this, &App::About);
    menu->addAction(tr("Sair"), this, &App::Quit);
    m_tray.setContextMenu(menu);
    connect(&m_muteTimer, &QTimer::timeout, this, &App::refreshMute);
    refreshMute();
    connect(&m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
        if (r == QSystemTrayIcon::Trigger)
            Toggle();
    });
}

bool App::muted() const
{
    return m_settings.value("silent", false).toBool()
        || m_settings.value("silentUntil", 0).toLongLong() > QDateTime::currentSecsSinceEpoch();
}

bool App::callsSilenced() const
{
    return muted() && !m_settings.value("callsWhenMuted", true).toBool();
}

void App::mute(qint64 until)
{
    m_settings.setValue("silent", until == 0);
    m_settings.setValue("silentUntil", qMax<qint64>(until, 0));
    refreshMute();
}

void App::refreshMute()
{
    const bool on = muted(), indefinite = m_settings.value("silent", false).toBool();
    const QDateTime until = QDateTime::fromSecsSinceEpoch(m_settings.value("silentUntil", 0).toLongLong());
    m_muteMenu->setTitle(!on ? tr("Silenciar notificações") : indefinite ? tr("Silenciado")
        : tr("Silenciado até %1").arg(until.toString(until.date() == QDate::currentDate() ? "HH:mm" : "dd/MM HH:mm")));
    m_unmute->setEnabled(on);
    // Consulta periódica em vez de um único disparo: continua certo depois de suspender o computador.
    on && !indefinite ? m_muteTimer.start(20000) : m_muteTimer.stop();
}

void App::hidePrivate(Notice &n) const
{
    const int level = m_settings.value("privacy", ShowAll).toInt();
    if (level == ShowAll)
        return;
    if (!n.call)
        n.body = tr("Nova mensagem");
    if (level == HideAll) {
        n.title = QStringLiteral("WhatsApp");
        n.image = {};
        n.hideName = true;
    }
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
    m_tray.setToolTip(n > 0 ? tr("Zapinho: %1 não lida(s)").arg(n) : QStringLiteral("Zapinho"));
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

void App::About()
{
    if (!m_about) {
        m_about = new QMessageBox;
        m_about->setAttribute(Qt::WA_DeleteOnClose);
        m_about->setWindowTitle(tr("Sobre o Zapinho"));
        m_about->setIconPixmap(QIcon(QStringLiteral(":/data/zapinho.svg")).pixmap(QSize(72, 72), devicePixelRatioF()));
        m_about->setText(tr("<h2>Zapinho</h2><p><b>Versão %1</b></p>").arg(qApp->applicationVersion())
            + (m_updates->newer().isEmpty() ? QString() : tr("<p>Nova versão disponível: %1</p>").arg(m_updates->newer())));
        m_about->setInformativeText(tr("<p>Cliente não oficial do WhatsApp para Linux.<br>Sem vínculo com o WhatsApp ou a Meta.</p>"
                                       "<p>Qt %1 · Chromium %2<br>Correções de segurança até a versão %3</p>"
                                       "<p><a href=\"%4\">Página do projeto no GitHub</a></p>")
                                        .arg(QString::fromLatin1(qVersion()), QString::fromLatin1(qWebEngineChromiumVersion()),
                                             QString::fromLatin1(qWebEngineChromiumSecurityPatchVersion()), kProject));
        m_about->addButton(tr("Fechar"), QMessageBox::RejectRole);
        m_about->setModal(false);
    }
    m_about->show();
    m_about->activateWindow();
}

void App::Quit()
{
    m_quitting = true;
    m_settings.setValue("geometry", saveGeometry());
    m_tray.hide();
    qApp->quit();
}

QString App::TestSet(const QString &key, const QString &value)
{
    if (!m_testing)
        return {};
    if (key == QLatin1String("menu")) {
        for (QAction *a : m_muteMenu->actions())
            if (a->text() == value)
                a->trigger();
    } else if (key == QLatin1String("check")) {
        m_updates->check();
    } else if (!key.isEmpty()) {
        m_settings.setValue(key, value);
    }
    refreshMute();
    return m_muteMenu->title() + (m_page->isAudioMuted() ? "|sem som" : "|com som");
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
    const std::shared_ptr<QWebEngineNotification> n(std::move(web));
    const bool call = Calls::isCallText(n->message());
    if (call ? callsSilenced() : muted())
        return;
    if (call)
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
    const auto openChat = [=, this] {
        m_actions->enqueue({chat, open, std::nullopt, [](bool ok, const QString &e, bool) {
            if (!ok)
                qWarning("Não abriu a conversa: %s", qPrintable(e));
        }, message});
    };
    // Guardada à parte porque uma falha pode precisar chamá-la de novo.
    const auto send = std::make_shared<std::function<void(const QString &)>>();
    const std::weak_ptr weakSend = send;
    *send = [=, this](const QString &text) {
        closeChatNotices(chat);
        const auto again = weakSend.lock();
        m_actions->enqueue({chat, open, text, [=, this](bool ok, const QString &error, bool canRetry) {
            if (!ok)
                replyFailed(chat, text, error, canRetry, [again](const QString &t) { (*again)(t); }, openChat);
        }, message});
    };
    const std::function<void(const QString &)> reply = [send](const QString &t) { (*send)(t); };
    notice.onReply = reply;
    notice.onAction = [=, this](const QString &action) {
        if (action == QLatin1String("quick-reply")) {
            m_popup = new ReplyPopup(chat, message, photo, reply);
            m_popup->present();
            return;
        }
        closeChatNotices(chat);
        if (action == QLatin1String("read")) {
            m_actions->enqueue({chat, open, std::nullopt, [](bool ok, const QString &e, bool) {
                if (!ok)
                    qWarning("Não marcou como lida: %s", qPrintable(e));
            }, message});
        } else {
            Show();
            openChat();
        }
    };

    hidePrivate(notice);
    const quint64 key = m_notifier.show(std::move(notice));
    m_byChat.insert(chat, key);
    // Lida no celular: o WhatsApp fecha a notificação e nós também.
    connect(n.get(), &QWebEngineNotification::closed, this, [=, this] {
        m_byChat.remove(chat, key);
        m_notifier.close(key);
    }, Qt::QueuedConnection);
    n->show();
}

void App::replyFailed(const QString &chat, const QString &text, const QString &error, bool canRetry,
                      std::function<void(const QString &)> send, std::function<void()> openChat)
{
    const int level = m_settings.value("privacy", ShowAll).toInt();
    Notice n;
    n.title = level == HideAll ? tr("Resposta não confirmada") : tr("Resposta não confirmada: %1").arg(chat);
    n.body = tr("Motivo: %1.").arg(error);
    if (!canRetry)
        n.body += tr(" Confira na conversa antes de reenviar.");
    if (level == ShowAll)
        n.body += tr("\nSua mensagem: %1").arg(text);
    if (canRetry)
        n.actions << std::pair{QStringLiteral("retry"), tr("Tentar de novo")};
    n.actions << std::pair{QStringLiteral("edit"), tr("Ver texto")};
    const auto used = std::make_shared<bool>(false); // dois cliques não enviam duas vezes
    n.onAction = [=, this](const QString &a) {
        if (a == QLatin1String("edit")) {
            m_popup = new ReplyPopup(chat, tr("Não confirmada: %1.").arg(error), {}, send);
            m_popup->input()->setText(text);
            m_popup->present();
        } else if (a == QLatin1String("retry")) {
            if (!std::exchange(*used, true))
                send(text);
        } else {
            Show();
            openChat();
        }
    };
    m_notifier.show(std::move(n));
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
