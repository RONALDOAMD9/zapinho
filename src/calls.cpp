#include "calls.h"
#include "notifier.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPointer>
#include <QRegularExpression>
#include <QVariantMap>
#include <QWebEnginePage>
#include <QWebEngineScript>

Calls::Calls(QWebEnginePage *page, Notifier *notifier, Host host, QObject *parent)
    : QObject(parent), m_page(page), m_notifier(notifier), m_host(std::move(host)), m_bar(new CallBar), m_mini(new CallMini)
{
    QFile f(QStringLiteral(":/src/call.js"));
    if (f.open(QIODevice::ReadOnly))
        m_script = QString::fromUtf8(f.readAll()).trimmed();
    connect(m_bar, &CallBar::command, this, [this](const QString &cmd) {
        run(cmd, m_state.name, [this, cmd](bool ok) {
            if (!ok && cmd == QLatin1String("hangup"))
                failed(tr("Não consegui desligar"));
        });
    });
    connect(m_bar, &CallBar::openRequested, this, [this] {
        m_miniDismissed = false;
        m_state.video ? openMini() : open();
    });
    connect(m_mini, &CallMini::openRequested, this, &Calls::open);
    connect(m_mini, &CallMini::minimizeRequested, this, [this] {
        m_miniDismissed = true;
        closeMini();
        poll();
    });
    // O toque começou: com o app na bandeja, acorda a página para ela desenhar a chamada.
    connect(page, &QWebEnginePage::recentlyAudibleChanged, this, [this](bool on) {
        if (on)
            m_audible = 10;
    });
    m_notifyDelay.setSingleShot(true);
    m_notifyDelay.setInterval(500);
    connect(&m_notifyDelay, &QTimer::timeout, this, &Calls::notify);
    connect(&m_timer, &QTimer::timeout, this, &Calls::poll);
    m_timer.start(700);
}

Calls::~Calls()
{
    closeMini();
    delete m_mini;
    delete m_bar;
}

void Calls::openMini()
{
    if (m_miniOpen)
        return;
    m_miniOpen = true;
    m_bar->hide();
    m_mini->update(m_state);
    m_mini->present(m_host.lendView());
    // A página leva um instante para se ajustar ao tamanho novo.
    QTimer::singleShot(m_mini->isVisible() ? 600 : 900, this, [this] {
        if (!m_miniOpen)
            return;
        run(QStringLiteral("mini"), m_state.name, [this](bool ok) {
            if (ok || !m_miniOpen || !m_state.present)
                return;
            qWarning("O painel da chamada não coube na janelinha; abrindo a janela inteira.");
            m_miniDismissed = true;
            open();
        });
    });
}

void Calls::closeMini()
{
    if (!m_miniOpen)
        return;
    m_miniOpen = false;
    run(QStringLiteral("unmini"), {});
    m_mini->hide();
    m_host.returnView();
}

void Calls::open()
{
    m_miniDismissed = true;
    closeMini();
    m_host.showWindow();
}

bool Calls::isCallText(const QString &body)
{
    static const QRegularExpression re(
        QStringLiteral("^\\W*((ligação|chamada) de (voz|vídeo|video)( recebida)?|incoming (voice|video) call)\\W*$"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    return re.match(body).hasMatch();
}

void Calls::absorb(const QImage &photo, std::function<void()> show)
{
    m_photo = photo;
    m_audible = 10; // é uma chamada: acorda a página mesmo antes do toque
    poll();
    if (m_state.incoming && m_notifyDelay.isActive()) {
        m_notifyDelay.stop();
        notify();
    }
    QTimer::singleShot(2000, this, [this, show] {
        if (!m_state.present) {
            m_photo = {};
            show();
        }
    });
}

void Calls::run(const QString &cmd, const QString &name, std::function<void(bool)> done)
{
    const QString args = QString::fromUtf8(QJsonDocument(QJsonArray{cmd, name}).toJson(QJsonDocument::Compact));
    const QPointer<Calls> self(this);
    m_page->runJavaScript(m_script + QStringLiteral("(...") + args + QStringLiteral(")"), QWebEngineScript::ApplicationWorld,
                          [self, done](const QVariant &v) {
        if (!self)
            return;
        if (done)
            done(v.toBool());
        self->poll();
    });
}

void Calls::poll()
{
    // Escondida, a página congela o vídeo e as animações; mantém acordada só durante a chamada.
    const bool wanted = m_state.present || m_audible > 0;
    if (m_audible > 0)
        --m_audible;
    if (!m_miniOpen && !m_host.windowVisible() && !m_host.pageBusy()) {
        if (wanted)
            m_page->setVisible(true);
        else if (m_awake)
            m_page->setVisible(false);
    }
    m_awake = wanted;

    const QPointer<Calls> self(this);
    m_page->runJavaScript(m_script + QStringLiteral("()"), QWebEngineScript::ApplicationWorld, [self](const QVariant &v) {
        if (!self)
            return;
        const QVariantMap m = v.toMap();
        CallState s;
        s.present = !m.isEmpty();
        s.incoming = m.value("incoming").toBool();
        s.video = m.value("video").toBool();
        s.muted = m.value("muted").toBool();
        s.camera = m.value("camera").toBool();
        s.name = m.value("name").toString();
        s.status = m.value("status").toString();
        self->apply(s);
    });
}

void Calls::apply(const CallState &s)
{
    const CallState old = std::exchange(m_state, s);
    m_host.tick(s);
    if (m_notice && (!s.incoming || s.name != old.name)) {
        m_notifier->close(m_notice);
        m_notice = 0;
    }
    if (s.incoming && (!old.incoming || s.name != old.name) && !m_host.silent())
        m_photo.isNull() ? m_notifyDelay.start() : notify();
    if (!s.incoming)
        m_notifyDelay.stop();
    if (old.present && !s.present)
        m_photo = {};

    if (!s.present)
        m_miniDismissed = false;
    const bool active = s.present && !s.incoming;
    if (m_miniOpen) {
        if (!active)
            closeMini();
        else {
            m_mini->update(s);
            // O WhatsApp pode recriar o painel no meio da chamada.
            m_page->runJavaScript(m_script + QStringLiteral("('mini')"), QWebEngineScript::ApplicationWorld);
        }
    } else if (active && s.video && !m_miniDismissed && !m_host.windowVisible()) {
        openMini();
    } else if (active && !m_host.windowActive()) {
        m_bar->update(s);
        m_bar->present();
    } else {
        m_bar->hide();
    }
}

void Calls::notify()
{
    const CallState &s = m_state;
    const QString name = s.name;
    Notice n;
    n.image = m_photo;
    n.title = name.isEmpty() ? tr("Chamada recebida") : name;
    n.body = s.video ? tr("Chamada de vídeo recebida") : tr("Chamada de voz recebida");
    n.call = true;
    // Com exatamente dois botões, o iRiS desenha os discos vermelho e verde de chamada.
    n.actions = {{QStringLiteral("decline"), tr("Recusar")}};
    if (s.video)
        n.actions << std::pair{QStringLiteral("accept-audio"), tr("Só áudio")}
                  << std::pair{QStringLiteral("accept"), tr("Com vídeo")};
    else
        n.actions << std::pair{QStringLiteral("accept"), tr("Atender")};
    n.onAction = [this, name](const QString &a) {
        if (a == QLatin1String("decline"))
            run(a, name, [this](bool ok) { if (!ok) failed(tr("Não consegui recusar a chamada")); });
        else if (a.startsWith(QLatin1String("accept")))
            answer(name, a == QLatin1String("accept-audio"));
        else
            m_host.showWindow();
    };
    m_host.hidePrivate(n);
    m_notice = m_notifier->show(std::move(n));
}

void Calls::answer(const QString &name, bool withoutCamera)
{
    const auto accept = [this, name] {
        run(QStringLiteral("accept"), name, [this, name](bool ok) {
            if (!ok)
                return failed(tr("Não consegui atender"));
            QTimer::singleShot(6000, this, [this, name] {
                if (m_state.incoming && m_state.name == name)
                    failed(tr("Não consegui atender"));
            });
        });
    };
    if (!withoutCamera || !m_state.camera)
        return accept();
    run(QStringLiteral("camera-off"), name);
    // Só atende depois de confirmar que a câmera está desligada.
    QTimer::singleShot(400, this, [this, name, accept] {
        const QPointer<Calls> self(this);
        m_page->runJavaScript(m_script + QStringLiteral("()"), QWebEngineScript::ApplicationWorld,
                              [self, accept](const QVariant &v) {
            if (!self)
                return;
            const QVariantMap m = v.toMap();
            if (m.isEmpty() || m.value("camera").toBool())
                self->failed(self->tr("Não consegui desligar a câmera antes de atender"));
            else
                accept();
        });
    });
}

void Calls::failed(const QString &what)
{
    if (!m_state.present)
        return; // a chamada já terminou
    m_host.showWindow();
    Notice n;
    n.title = what;
    n.body = tr("Use os botões na janela do Zapinho.");
    m_notifier->show(std::move(n));
}
