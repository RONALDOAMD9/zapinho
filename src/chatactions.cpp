#include "chatactions.h"
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>
#include <QVariantMap>
#include <QWebEnginePage>
#include <QWebEngineScript>

ChatActions::ChatActions(QWebEnginePage *page, std::function<bool()> windowVisible, QObject *parent)
    : QObject(parent), m_page(page), m_windowVisible(std::move(windowVisible))
{
    QFile f(QStringLiteral(":/src/chat.js"));
    if (f.open(QIODevice::ReadOnly))
        m_script = QString::fromUtf8(f.readAll()).trimmed();
}

void ChatActions::enqueue(Job job)
{
    m_queue.enqueue(std::move(job));
    if (!m_busy)
        next();
}

void ChatActions::next()
{
    if (m_queue.isEmpty())
        return;
    m_busy = true;
    const Job &job = m_queue.head();
    // Com a janela na bandeja a página fica "oculta" e não renderiza a conversa.
    m_page->setVisible(true);
    if (!job.text)
        spoofFocus(true);
    job.openChat();

    const int id = ++m_id;
    const QJsonArray args{id, job.chat, job.text ? QJsonValue(*job.text) : QJsonValue(), job.preview};
    const QString list = QString::fromUtf8(QJsonDocument(args).toJson(QJsonDocument::Compact));
    m_page->runJavaScript(m_script + QStringLiteral("(...") + list + QStringLiteral(");"),
                          QWebEngineScript::ApplicationWorld);
    poll(id, 150); // ~30 s, acima da soma dos prazos do script
}

void ChatActions::poll(int id, int triesLeft)
{
    QTimer::singleShot(200, this, [=, this] {
        m_page->runJavaScript(QStringLiteral("window.__zapinho?.[%1]").arg(id), QWebEngineScript::ApplicationWorld,
                              [=, this](const QVariant &v) {
            if (!m_busy || id != m_id)
                return;
            const QVariantMap s = v.toMap();
            if (s.value(QStringLiteral("done")).toBool())
                finish(s.value(QStringLiteral("ok")).toBool(), s.value(QStringLiteral("error")).toString(),
                       s.value(QStringLiteral("retry")).toBool());
            else if (triesLeft <= 0)
                finish(false, tr("o WhatsApp não respondeu a tempo"), false);
            else
                poll(id, triesLeft - 1);
        });
    });
}

void ChatActions::finish(bool ok, const QString &error, bool canRetry)
{
    const bool read = !m_queue.head().text;
    // Marcar como lida: o WhatsApp precisa de um instante com a conversa em foco.
    QTimer::singleShot(read && ok ? 1500 : 0, this, [=, this] {
        if (read)
            spoofFocus(false);
        const Job job = m_queue.dequeue();
        m_busy = false;
        if (m_queue.isEmpty() && !m_windowVisible())
            m_page->setVisible(false);
        if (job.done)
            job.done(ok, error, canRetry);
        if (!m_busy)
            next();
    });
}

void ChatActions::spoofFocus(bool on)
{
    // Precisa do mundo principal para que a própria página enxergue a mudança.
    m_page->runJavaScript(on
        ? QStringLiteral("document.hasFocus=()=>true;window.dispatchEvent(new Event('focus'));")
        : QStringLiteral("delete document.hasFocus;if(!document.hasFocus())window.dispatchEvent(new Event('blur'));"));
}
