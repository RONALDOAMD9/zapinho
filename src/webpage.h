#pragma once
#include <QSettings>
#include <QWebEnginePage>

class WebPage : public QWebEnginePage {
    Q_OBJECT
public:
    WebPage(QWebEngineProfile *profile, const QUrl &home, QSettings *settings, QObject *parent);
    static void openExternal(const QUrl &url);

protected:
    bool acceptNavigationRequest(const QUrl &url, NavigationType type, bool isMainFrame) override;

private:
    void onPermission(QWebEnginePermission permission);
    QUrl m_home;
    QSettings *m_settings;
};
