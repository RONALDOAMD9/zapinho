#pragma once
#include <QNetworkAccessManager>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <functional>

class QSettings;

// Uma vez por dia pergunta ao GitHub qual é a última versão. Não envia nada sobre você nem instala nada.
class Updates : public QObject {
    Q_OBJECT
public:
    // canNotify: falso adia a consulta (por exemplo, com as notificações silenciadas).
    Updates(QSettings *settings, const QUrl &latest, std::function<bool()> canNotify, QObject *parent);
    void start();
    void check();
    QString newer() const; // versão mais nova já encontrada, ou vazio

signals:
    void found(const QString &version); // só na primeira vez de cada versão

private:
    void tick();

    QSettings *m_settings;
    QUrl m_latest;
    std::function<bool()> m_canNotify;
    QNetworkAccessManager m_net;
    QTimer m_timer;
};
