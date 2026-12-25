#pragma once
#include "roundpanel.h"
#include <QImage>
#include <functional>

class QLineEdit;

// Caixinha de resposta sobre a tela, para shells que não desenham o campo na notificação.
class ReplyPopup : public RoundPanel {
    Q_OBJECT
public:
    ReplyPopup(const QString &chat, const QString &message, const QImage &photo,
               std::function<void(const QString &)> onSend);
    void present();
    QLineEdit *input() const { return m_input; }

protected:
    void keyPressEvent(QKeyEvent *e) override;

private:
    void send();
    QLineEdit *m_input;
    std::function<void(const QString &)> m_onSend;
};
