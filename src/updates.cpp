#include "updates.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QNetworkReply>
#include <QSettings>
#include <QVersionNumber>

Updates::Updates(QSettings *settings, const QUrl &latest, std::function<bool()> canNotify, QObject *parent)
    : QObject(parent), m_settings(settings), m_latest(latest), m_canNotify(std::move(canNotify))
{
    connect(&m_timer, &QTimer::timeout, this, &Updates::tick);
}

void Updates::start()
{
    QTimer::singleShot(60000, this, &Updates::tick);
    m_timer.start(3600000); // de hora em hora só confere se já passou um dia
}

void Updates::tick()
{
    const qint64 age = QDateTime::currentSecsSinceEpoch() - m_settings->value("updates/checked", 0).toLongLong();
    if (m_settings->value("updates/enabled", true).toBool() && m_canNotify() && (age < 0 || age >= 86400))
        check();
}

void Updates::check()
{
    QNetworkRequest req(m_latest);
    req.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("zapinho"));
    req.setTransferTimeout(20000);
    // A página "latest" redireciona para ".../releases/tag/vX.Y.Z". A API do GitHub daria o mesmo, mas
    // tem um limite por endereço IP, que em muitos provedores é dividido entre vários clientes.
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    QNetworkReply *reply = m_net.head(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError)
            return; // tenta de novo na próxima hora
        const QString tag = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl().path()
                                .section(QStringLiteral("/releases/tag/"), 1);
        const auto version = QVersionNumber::fromString(tag.startsWith(u'v') ? tag.mid(1) : tag);
        if (version.isNull())
            return;
        m_settings->setValue("updates/checked", QDateTime::currentSecsSinceEpoch());
        const bool seen = m_settings->value("updates/latest").toString() == version.toString();
        m_settings->setValue("updates/latest", version.toString());
        if (!seen && !newer().isEmpty())
            emit found(newer());
    });
}

QString Updates::newer() const
{
    const QString latest = m_settings->value("updates/latest").toString();
    return QVersionNumber::fromString(latest) > QVersionNumber::fromString(QCoreApplication::applicationVersion())
        ? latest : QString();
}
