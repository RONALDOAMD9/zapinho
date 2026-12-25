#pragma once
#include "callbar.h"
#include "callmini.h"
#include <QImage>
#include <QObject>
#include <QTimer>
#include <functional>

class Notifier;
struct Notice;
class QWebEnginePage;

// Acompanha a tela de chamada da página e a leva para a notificação e a barrinha.
class Calls : public QObject {
    Q_OBJECT
public:
    struct Host {
        std::function<bool()> windowVisible, windowActive, silent, pageBusy;
        std::function<void(Notice &)> hidePrivate; // aplica a opção de ocultar conteúdo
        std::function<void(const CallState &)> tick;
        std::function<void()> showWindow;
        std::function<QWidget *()> lendView; // tira a página da janela principal
        std::function<void()> returnView;
    };
    Calls(QWebEnginePage *page, Notifier *notifier, Host host, QObject *parent);
    ~Calls() override;
    // O WhatsApp também notifica a chamada. Se ela estiver mesmo tocando, aproveita só a foto
    // e a descarta; se não, chama `show` para exibi-la normalmente.
    static bool isCallText(const QString &body);
    void absorb(const QImage &photo, std::function<void()> show);
    CallBar *bar() const { return m_bar; }
    CallMini *mini() const { return m_mini; }
    void bringBack() { open(); }
    void closeMini(); // devolve a página à janela principal

private:
    void poll();
    void apply(const CallState &s);
    void notify();
    void answer(const QString &name, bool withoutCamera);
    void run(const QString &cmd, const QString &name, std::function<void(bool)> done = {});
    void failed(const QString &what);

    QWebEnginePage *m_page;
    Notifier *m_notifier;
    Host m_host;
    void openMini();
    void open();

    CallBar *m_bar;
    CallMini *m_mini;
    bool m_miniOpen = false;
    bool m_miniDismissed = false; // ocultada nesta chamada
    QTimer m_timer;
    QString m_script;
    CallState m_state;
    quint64 m_notice = 0;
    QTimer m_notifyDelay; // espera curta pela foto
    QImage m_photo;
    int m_audible = 0; // ciclos restantes com a página acordada à espera de uma chamada
    bool m_awake = false;
};
