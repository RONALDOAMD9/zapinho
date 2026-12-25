#pragma once
#include "notifier.h"
#include <QMainWindow>
#include <QPointer>
#include <QSettings>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QUrl>
#include <memory>

class Calls;
class ChatActions;
class QMenu;
class QMessageBox;
class QWebEngineDownloadRequest;
class QWebEngineNotification;
class QWebEngineProfile;
class QWebEngineView;
class ReplyPopup;
class Updates;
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
    Q_SCRIPTABLE void About();
    Q_SCRIPTABLE void Quit();
    Q_SCRIPTABLE QString TestCallBar(const QString &button); // idem
    Q_SCRIPTABLE QString TestSet(const QString &key, const QString &value); // idem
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
    enum Privacy { ShowAll, NameOnly, HideAll };
    void hidePrivate(Notice &n) const;
    bool muted() const;
    bool callsSilenced() const;
    void mute(qint64 untilSecs); // 0: até reativar; -1: reativa
    void refreshMute();
    void replyFailed(const QString &chat, const QString &text, const QString &error, bool canRetry,
                     std::function<void(const QString &)> send, std::function<void()> openChat);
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
    Updates *m_updates;
    QMultiHash<QString, quint64> m_byChat;
    QMenu *m_muteMenu = nullptr;
    QAction *m_unmute = nullptr;
    QTimer m_muteTimer;
    int m_unread = -1;
    QPointer<ReplyPopup> m_popup;
    QPointer<QMessageBox> m_about;
    const bool m_testing;
    bool m_quitting = false;
};
