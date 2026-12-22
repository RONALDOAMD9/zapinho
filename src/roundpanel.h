#pragma once
#include <QWidget>

// Painel flutuante de cantos arredondados, nas cores do tema.
class RoundPanel : public QWidget {
public:
    RoundPanel(Qt::WindowFlags flags, qreal radius);
    static QString buttonStyle(); // botões em cápsula; objectName "hangup" fica vermelho

protected:
    void paintEvent(QPaintEvent *) override;

private:
    qreal m_radius;
};
