#include "callmini.h"
#include "overlay.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QScreen>
#include <QVBoxLayout>

CallMini::CallMini()
    : RoundPanel(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus, 22)
{
    setAttribute(Qt::WA_ShowWithoutActivating);
    setWindowTitle(tr("Chamada de vídeo"));
    setStyleSheet(buttonStyle());
    m_title = new QLabel;
    m_title->setTextFormat(Qt::PlainText);
    m_title->setAttribute(Qt::WA_TransparentForMouseEvents); // arrastar pelo título
    auto *open = new QPushButton(tr("Abrir"));
    auto *minimize = new QPushButton(tr("Ocultar"));
    connect(open, &QPushButton::clicked, this, &CallMini::openRequested);
    connect(minimize, &QPushButton::clicked, this, &CallMini::minimizeRequested);
    auto *header = new QHBoxLayout;
    header->setContentsMargins(8, 0, 0, 0);
    header->addWidget(m_title, 1);
    header->addWidget(open);
    header->addWidget(minimize);
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(10, 10, 10, 16);
    m_layout->setSpacing(8);
    m_layout->addLayout(header);
    setFixedSize(440, 440);
}

void CallMini::update(const CallState &s)
{
    m_title->setText(fontMetrics().elidedText(s.name + QStringLiteral("  ") + s.status, Qt::ElideRight, 220));
}

void CallMini::present(QWidget *view)
{
    m_layout->addWidget(view, 1);
    view->show();
    placeOverlay(this, Overlay::Corner, m_offset);
    show();
}

void CallMini::mousePressEvent(QMouseEvent *e) { m_grab = e->position().toPoint(); }

void CallMini::mouseMoveEvent(QMouseEvent *e)
{
    if (!(e->buttons() & Qt::LeftButton))
        return;
    // A posição é relativa à janela, que se move junto: a diferença é o que falta andar.
    const QPoint d = e->position().toPoint() - m_grab;
    const QSize area = screen()->size() - size();
    m_offset = QPoint(qBound(0, m_offset.x() - d.x(), qMax(0, area.width())),
                      qBound(0, m_offset.y() - d.y(), qMax(0, area.height())));
    placeOverlay(this, Overlay::Corner, m_offset);
    QWidget::update();
}
