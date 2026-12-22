#pragma once
#include "callbar.h"

class QVBoxLayout;

// Janelinha flutuante com a chamada: recebe emprestada a própria página do WhatsApp,
// que mostra só o painel da chamada enquanto está aqui (ver "mini" em call.js).
class CallMini : public RoundPanel {
    Q_OBJECT
public:
    CallMini();
    void update(const CallState &s);
    void present(QWidget *view);
signals:
    void openRequested();
    void minimizeRequested();

protected:
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;

private:
    QLabel *m_title;
    QVBoxLayout *m_layout;
    QPoint m_grab, m_offset{24, 24}; // distância dos cantos direito e inferior
};
