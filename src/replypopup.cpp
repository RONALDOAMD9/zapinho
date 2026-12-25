#include "replypopup.h"
#include "overlay.h"
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>

static QPixmap roundPhoto(const QImage &photo, int size, qreal dpr)
{
    QPixmap out(QSize(size, size) * dpr);
    out.setDevicePixelRatio(dpr);
    out.fill(Qt::transparent);
    QPainter p(&out);
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QPainterPath circle;
    circle.addEllipse(0, 0, size, size);
    p.setClipPath(circle);
    const int side = qMin(photo.width(), photo.height()); // recorte central, sem distorcer
    p.drawImage(QRectF(0, 0, size, size), photo,
                QRectF((photo.width() - side) / 2.0, (photo.height() - side) / 2.0, side, side));
    return out;
}

ReplyPopup::ReplyPopup(const QString &chat, const QString &message, const QImage &photo,
                       std::function<void(const QString &)> onSend)
    : RoundPanel(Qt::Dialog | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint, 26), m_onSend(std::move(onSend))
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(tr("Responder"));
    setStyleSheet(buttonStyle() + QStringLiteral(
        "QLineEdit{border:1px solid rgba(128,128,128,90);border-radius:16px;padding:0 14px;min-height:30px;max-height:30px;"
        "background:palette(base);color:palette(text)}"
        "QLineEdit:focus{border-color:palette(highlight)}"
        "QPushButton:disabled{color:rgba(128,128,128,160)}"));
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
        pic->setPixmap(roundPhoto(photo, 44, devicePixelRatioF()));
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
    all->setContentsMargins(18, 16, 18, 16);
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
        RoundPanel::keyPressEvent(e);
}
