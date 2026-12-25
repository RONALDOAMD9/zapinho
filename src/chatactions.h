#pragma once
#include <QObject>
#include <QQueue>
#include <functional>
#include <optional>

class QWebEnginePage;

// Executa, uma por vez, ações em conversas: abrir, responder ou marcar como lida.
class ChatActions : public QObject {
    Q_OBJECT
public:
    // canRetry: falso se a mensagem pode já ter sido enviada.
    using Done = std::function<void(bool ok, const QString &error, bool canRetry)>;
    struct Job {
        QString chat;
        std::function<void()> openChat;
        std::optional<QString> text; // ausente: marcar como lida
        Done done;
        QString preview = {}; // texto da mensagem, para distinguir conversas de mesmo nome
    };
    ChatActions(QWebEnginePage *page, std::function<bool()> windowVisible, QObject *parent);
    void enqueue(Job job);
    bool busy() const { return m_busy; }

private:
    void next();
    void poll(int id, int triesLeft);
    void finish(bool ok, const QString &error, bool canRetry);
    void spoofFocus(bool on);

    QWebEnginePage *m_page;
    std::function<bool()> m_windowVisible;
    QQueue<Job> m_queue;
    bool m_busy = false;
    int m_id = 0;
    QString m_script;
};
