#pragma once
#include "notifier.h"
#include <QMainWindow>
#include <QPointer>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QUrl>
#include <memory>

class Calls;
class ChatActions;
class QWebEngineDownloadRequest;
class QWebEngineNotification;
class QWebEngineProfile;
class QWebEngineView;
class ReplyPopup;
class WebPage;

class App : public QMainWindow {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "io.github.zapinho.App")
public:
    App(const QUrl &home, bool testing);
    ~App() override;

public slots: // também expostos no D-Bus
    Q_SCRIPTABLE void Show();
    Q_SCRIPTABLE void Toggle();
    Q_SCRIPTABLE void Quit();
    Q_SCRIPTABLE QString TestCallBar(const QString &button); // idem
    Q_SCRIPTABLE bool TestType(const QString &text); // só com --test-url

protected:
    void closeEvent(QCloseEvent *e) override;

private:
    void buildTray();
    void setUnread(int n);
    void present(std::unique_ptr<QWebEngineNotification> web);
    void presentMessage(const std::shared_ptr<QWebEngineNotification> &n);
    void closeChatNotices(const QString &chat);
    void onDownload(QWebEngineDownloadRequest *d);
    static QString autostartPath();
    void setAutostart(bool on);

    QSettings m_settings;
    QWebEngineProfile *m_profile;
    WebPage *m_page;
    QWebEngineView *m_view;
    QSystemTrayIcon m_tray;
    Notifier m_notifier;
    ChatActions *m_actions;
    Calls *m_calls;
    QMultiHash<QString, quint64> m_byChat;
    int m_unread = -1;
    QPointer<ReplyPopup> m_popup;
    const bool m_testing;
    bool m_quitting = false;
};
