#include "callbar.h"
#include "overlay.h"
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

CallBar::CallBar()
    : RoundPanel(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::WindowDoesNotAcceptFocus, 29)
{
    setAttribute(Qt::WA_ShowWithoutActivating);
    setWindowTitle(tr("Chamada"));
    setStyleSheet(buttonStyle());
    m_name = new QLabel;
    m_status = new QLabel;
    for (QLabel *l : {m_name, m_status})
        l->setTextFormat(Qt::PlainText);
    QFont bold = m_name->font();
    bold.setBold(true);
    m_name->setFont(bold);
    auto *texts = new QVBoxLayout;
    texts->setSpacing(0);
    texts->addWidget(m_name);
    texts->addWidget(m_status);

    m_mic = new QPushButton;
    m_camera = new QPushButton;
    m_open = new QPushButton;
    auto *end = new QPushButton(tr("Desligar"));
    end->setObjectName("hangup");
    connect(m_mic, &QPushButton::clicked, this, [this] { emit command(m_mic->property("cmd").toString()); });
    connect(m_camera, &QPushButton::clicked, this, [this] { emit command(m_camera->property("cmd").toString()); });
    connect(end, &QPushButton::clicked, this, [this] { emit command(QStringLiteral("hangup")); });
    connect(m_open, &QPushButton::clicked, this, &CallBar::openRequested);

    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(24, 10, 13, 10);
    row->setSpacing(8);
    row->addLayout(texts, 1);
    row->addSpacing(12);
    for (QPushButton *b : {m_mic, m_camera, m_open, end})
        row->addWidget(b);
    setFixedSize(640, 58);
}

void CallBar::update(const CallState &s)
{
    m_name->setText(fontMetrics().elidedText(s.name, Qt::ElideRight, 150));
    m_status->setText(fontMetrics().elidedText(s.status, Qt::ElideRight, 150));
    m_mic->setText(s.muted ? tr("Ativar microfone") : tr("Mudo"));
    m_mic->setProperty("cmd", s.muted ? "unmute" : "mute");
    m_camera->setText(s.camera ? tr("Desligar câmera") : tr("Ligar câmera"));
    m_camera->setProperty("cmd", s.camera ? "camera-off" : "camera-on");
    m_open->setText(s.video ? tr("Ver vídeo") : tr("Abrir"));
}

void CallBar::present()
{
    if (isVisible())
        return;
    placeOverlay(this, Overlay::Bottom);
    show();
}
