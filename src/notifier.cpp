#include "notifier.h"
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>

static const QString kService = QStringLiteral("org.freedesktop.Notifications");
static const QString kPath = QStringLiteral("/org/freedesktop/Notifications");
static constexpr int kMaxEntries = 200;

// Formato (iiibiiay) da dica "image-data".
struct DBusImage { QImage img; };
Q_DECLARE_METATYPE(DBusImage)

QDBusArgument &operator<<(QDBusArgument &a, const DBusImage &d)
{
    const QImage &i = d.img;
    a.beginStructure();
    a << i.width() << i.height() << int(i.bytesPerLine()) << true << 8 << 4
      << QByteArray(reinterpret_cast<const char *>(i.constBits()), i.sizeInBytes());
    a.endStructure();
    return a;
}
const QDBusArgument &operator>>(const QDBusArgument &a, DBusImage &) { return a; }

static QDBusMessage call(const char *method)
{
    return QDBusMessage::createMethodCall(kService, kPath, kService, QLatin1String(method));
}

Notifier::Notifier(QObject *parent) : QObject(parent)
{
    qDBusRegisterMetaType<DBusImage>();
    auto bus = QDBusConnection::sessionBus();
    bus.connect(kService, kPath, kService, "ActionInvoked", this, SLOT(onActionInvoked(uint,QString)));
    bus.connect(kService, kPath, kService, "NotificationReplied", this, SLOT(onReplied(uint,QString)));
    // NotificationClosed é ignorado de propósito: alguns servidores o emitem
    // antes da resposta, ou mantêm a notificação no histórico.
    auto *watcher = new QDBusServiceWatcher(kService, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
            [this](const QString &, const QString &, const QString &owner) {
        // Um servidor novo recomeça a numeração; ids antigos apontariam para conversas erradas.
        m_byId.clear();
        m_entries.clear();
        m_order.clear();
        if (!owner.isEmpty())
            queryCapabilities();
    });
    queryCapabilities();
}

void Notifier::queryCapabilities()
{
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call("GetCapabilities")), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<QStringList> r = *w;
        m_inlineReply = !r.isError() && r.value().contains(QStringLiteral("inline-reply"));
    });
    // O Quickshell anuncia inline-reply, mas cabe a cada tema desenhar o campo, e muitos
    // não desenham. Nele o botão Responder vai sempre junto.
    auto *i = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call("GetServerInformation")), this);
    connect(i, &QDBusPendingCallWatcher::finished, this, [this, i] {
        i->deleteLater();
        const QDBusMessage r = i->reply();
        m_replyButton = r.arguments().value(0).toString().contains(QLatin1String("quickshell"), Qt::CaseInsensitive);
    });
}

quint64 Notifier::show(Notice n)
{
    const bool isCall = n.call;
    QStringList actions{QStringLiteral("default"), tr("Abrir")};
    QVariantMap hints{{QStringLiteral("desktop-entry"), QStringLiteral("zapinho")},
                      {QStringLiteral("category"), QStringLiteral("im.received")}};
    if (isCall) {
        hints[QStringLiteral("urgency")] = QVariant::fromValue(uchar(2));
        hints[QStringLiteral("category")] = QStringLiteral("call.incoming");
    }
    if (n.canReply) {
        if (m_inlineReply) {
            actions << QStringLiteral("inline-reply") << tr("Responder");
            hints[QStringLiteral("x-kde-reply-placeholder-text")] = n.hideName ? tr("Responder…") : tr("Responder a %1…").arg(n.title);
            hints[QStringLiteral("x-kde-reply-submit-button-text")] = tr("Enviar");
        }
        if (m_replyButton || !m_inlineReply)
            actions << QStringLiteral("quick-reply") << tr("Responder");
    }
    for (const auto &[id, label] : n.actions)
        actions << id << label;
    if (!n.image.isNull()) {
        const QImage img = n.image.scaled(128, 128, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                               .convertToFormat(QImage::Format_RGBA8888);
        hints[QStringLiteral("image-data")] = QVariant::fromValue(DBusImage{img});
    }

    const quint64 key = m_next++;
    QDBusMessage m = call("Notify");
    m << QStringLiteral("Zapinho") << 0u << QStringLiteral("zapinho") << n.title
      << n.body.toHtmlEscaped() << actions << hints << (isCall ? 60000 : -1);
    m_entries.insert(key, {std::move(n), 0, false});
    m_order << key;
    while (m_order.size() > kMaxEntries) {
        const quint64 old = m_order.takeFirst();
        m_byId.remove(m_entries.take(old).id);
    }

    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, key] {
        w->deleteLater();
        const QDBusPendingReply<uint> r = *w;
        if (r.isError()) {
            qWarning("Falha ao notificar: %s", qPrintable(r.error().message()));
            return;
        }
        const auto it = m_entries.find(key);
        if (it == m_entries.end())
            return;
        it->id = r.value();
        m_byId.insert(it->id, key);
        if (it->closed)
            close(key);
    });
    return key;
}

void Notifier::close(quint64 key)
{
    const auto it = m_entries.find(key);
    if (it == m_entries.end())
        return;
    if (!it->id) { // ainda esperando o servidor
        it->closed = true;
        return;
    }
    QDBusMessage m = call("CloseNotification");
    m << it->id;
    QDBusConnection::sessionBus().send(m);
    m_byId.remove(it->id);
    m_entries.erase(it);
    m_order.removeOne(key);
}

void Notifier::onActionInvoked(uint id, const QString &action)
{
    const auto it = m_entries.constFind(keyOf(id));
    if (it == m_entries.cend() || action == QLatin1String("inline-reply"))
        return;
    const auto fn = it->notice.onAction; // cópia: o callback pode fechar a entrada
    if (fn)
        fn(action);
}

void Notifier::onReplied(uint id, const QString &text)
{
    const auto it = m_entries.constFind(keyOf(id));
    if (it == m_entries.cend() || text.trimmed().isEmpty())
        return;
    const auto fn = it->notice.onReply;
    if (fn)
        fn(text.trimmed());
}
