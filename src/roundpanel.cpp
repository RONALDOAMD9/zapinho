#include "roundpanel.h"
#include <QPainter>

RoundPanel::RoundPanel(Qt::WindowFlags flags, qreal radius) : QWidget(nullptr, flags), m_radius(radius)
{
    setAttribute(Qt::WA_TranslucentBackground);
}

QString RoundPanel::buttonStyle()
{
    return QStringLiteral(
        "QPushButton{border:1px solid rgba(128,128,128,70);border-radius:16px;padding:0 14px;min-height:30px;max-height:30px;"
        "background:rgba(128,128,128,40);color:palette(window-text)}"
        "QPushButton:hover{background:rgba(128,128,128,90)}"
        "QPushButton#hangup{background:#c62828;border-color:#c62828;color:white;font-weight:bold}"
        "QPushButton#hangup:hover{background:#e53935}");
}

void RoundPanel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QColor border = palette().color(QPalette::WindowText);
    border.setAlpha(45);
    p.setPen(border);
    p.setBrush(palette().color(QPalette::Window));
    p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), m_radius, m_radius);
}
