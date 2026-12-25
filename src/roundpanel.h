#pragma once
#include <QWidget>

// Painel flutuante de cantos arredondados, nas cores do tema.
class RoundPanel : public QWidget {
public:
    RoundPanel(Qt::WindowFlags flags, qreal radius);
    static QString buttonStyle(); // botões em cápsula; objectName "hangup" fica vermelho

    // Espera um instante entre fechar um painel e abrir outro: no Wayland, trocas em sequência
    // podem levar o compositor a encerrar a conexão, e o app cairia no meio da chamada.
    void setVisible(bool on) override;

protected:
    void paintEvent(QPaintEvent *) override;

private:
    qreal m_radius;
    bool m_wanted = false;
};
