#pragma once
#include <QDBusInterface>
#include <QHash>
#include <QImage>
#include <QObject>
#include <functional>

struct Notice {
    QString title;
    QString body; // texto puro; o escape de marcação é feito no envio
    QImage image;
    bool canReply = false;
    bool hideName = false; // não citar o contato no campo de resposta
    bool call = false; // urgente e visível enquanto toca
    QList<std::pair<QString, QString>> actions; // id, rótulo
    std::function<void(const QString &action)> onAction;
    std::function<void(const QString &text)> onReply;
};

// Fala direto com org.freedesktop.Notifications, porque a resposta embutida
// (inline-reply) não é exposta pelo QSystemTrayIcon.
class Notifier : public QObject {
    Q_OBJECT
public:
    explicit Notifier(QObject *parent = nullptr);
    // Devolve uma chave local, válida antes mesmo de o servidor responder.
    quint64 show(Notice notice);
    void close(quint64 key);

private slots:
    void onActionInvoked(uint id, const QString &action);
    void onReplied(uint id, const QString &text);

private:
    struct Entry { Notice notice; uint id = 0; bool closed = false; };
    quint64 keyOf(uint id) const { return m_byId.value(id, 0); }
    void queryCapabilities();

    QHash<quint64, Entry> m_entries;
    QHash<uint, quint64> m_byId;
    QList<quint64> m_order;
    quint64 m_next = 1;
    bool m_inlineReply = false;
    bool m_replyButton = true;
};
