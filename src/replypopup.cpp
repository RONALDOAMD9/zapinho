#include "replypopup.h"
#include "overlay.h"
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

ReplyPopup::ReplyPopup(const QString &chat, const QString &message, const QImage &photo,
                       std::function<void(const QString &)> onSend)
    : QFrame(nullptr, Qt::Dialog | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint), m_onSend(std::move(onSend))
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Responder"));
    setFrameShape(QFrame::StyledPanel);
    setFixedWidth(440);

    auto *title = new QLabel(chat);
    title->setTextFormat(Qt::PlainText); // conteúdo vem de terceiros
    QFont bold = title->font();
    bold.setBold(true);
    title->setFont(bold);
    auto *body = new QLabel(message.size() > 300 ? message.left(300) + QStringLiteral("…") : message);
    body->setTextFormat(Qt::PlainText);
    body->setWordWrap(true);
    for (QLabel *l : {title, body}) // nomes ou palavras enormes não alargam a caixa
        l->setSizePolicy(QSizePolicy::Ignored, l->sizePolicy().verticalPolicy());

    auto *texts = new QVBoxLayout;
    texts->addWidget(title);
    texts->addWidget(body);
    auto *top = new QHBoxLayout;
    top->setSpacing(12);
    if (!photo.isNull()) {
        auto *pic = new QLabel;
        pic->setPixmap(QPixmap::fromImage(photo.scaled(44, 44, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        top->addWidget(pic, 0, Qt::AlignTop);
    }
    top->addLayout(texts, 1);

    m_input = new QLineEdit;
    m_input->setPlaceholderText(tr("Enter envia, Esc cancela"));
    auto *button = new QPushButton(tr("Enviar"));
    button->setEnabled(false);
    connect(m_input, &QLineEdit::textChanged, button,
            [button](const QString &t) { button->setEnabled(!t.trimmed().isEmpty()); });
    connect(m_input, &QLineEdit::returnPressed, this, &ReplyPopup::send);
    connect(button, &QPushButton::clicked, this, &ReplyPopup::send);
    auto *row = new QHBoxLayout;
    row->addWidget(m_input, 1);
    row->addWidget(button);

    auto *all = new QVBoxLayout(this);
    all->setContentsMargins(16, 14, 16, 14);
    all->setSpacing(12);
    all->addLayout(top);
    all->addLayout(row);
}

void ReplyPopup::present()
{
    adjustSize();
    placeOverlay(this, Overlay::TopWithKeyboard);
    show();
    raise();
    activateWindow();
    m_input->setFocus();
}

void ReplyPopup::send()
{
    const QString text = m_input->text().trimmed();
    if (text.isEmpty())
        return;
    const auto fn = std::exchange(m_onSend, nullptr); // Enter repetido não envia duas vezes
    close();
    if (fn)
        fn(text);
}

void ReplyPopup::keyPressEvent(QKeyEvent *e)
{
    if (e->key() == Qt::Key_Escape)
        close();
    else
        QFrame::keyPressEvent(e);
}
