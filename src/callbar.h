#pragma once
#include "roundpanel.h"

class QLabel;
class QPushButton;

struct CallState {
    bool present = false, incoming = false, video = false, muted = false, camera = false;
    QString name, status;
};

// Controles da chamada sobre a tela, para quando a janela principal não está à vista.
class CallBar : public RoundPanel {
    Q_OBJECT
public:
    CallBar();
    void update(const CallState &s);
    void present();
signals:
    void command(const QString &cmd);
    void openRequested();
private:
    QLabel *m_name, *m_status;
    QPushButton *m_mic, *m_camera, *m_open;
};
