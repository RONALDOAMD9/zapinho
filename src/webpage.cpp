#include "webpage.h"
#include <QDesktopServices>
#include <QMessageBox>
#include <QWebEngineNewWindowRequest>
#include <QWebEnginePermission>
#include <QWebEngineView>

WebPage::WebPage(QWebEngineProfile *profile, const QUrl &home, QSettings *settings, QObject *parent)
    : QWebEnginePage(profile, parent), m_home(home), m_settings(settings)
{
    connect(this, &QWebEnginePage::permissionRequested, this, &WebPage::onPermission);
    connect(this, &QWebEnginePage::newWindowRequested, this,
            [](QWebEngineNewWindowRequest &r) { openExternal(r.requestedUrl()); });
}

void WebPage::openExternal(const QUrl &url)
{
    static const QStringList ok{"http", "https", "mailto", "tel"};
    if (ok.contains(url.scheme()))
        QDesktopServices::openUrl(url);
}

bool WebPage::acceptNavigationRequest(const QUrl &url, NavigationType type, bool isMainFrame)
{
    if (!isMainFrame || (url.host() == m_home.host() && url.scheme() == m_home.scheme()))
        return true;
    if (type == NavigationTypeLinkClicked)
        openExternal(url);
    return false;
}

void WebPage::onPermission(QWebEnginePermission p)
{
    using T = QWebEnginePermission::PermissionType;
    if (p.origin().host() != m_home.host())
        return p.deny();
    bool mic = false, camera = false;
    switch (p.permissionType()) {
    case T::Notifications:
    case T::ClipboardReadWrite:
        return p.grant();
    case T::MediaAudioCapture: mic = true; break;
    case T::MediaVideoCapture: camera = true; break;
    case T::MediaAudioVideoCapture: mic = camera = true; break;
    default:
        return p.deny();
    }
    // O Qt nunca guarda permissões de microfone e câmera; guardamos nós.
    const bool askMic = mic && !m_settings->value("allow/microphone", false).toBool();
    const bool askCamera = camera && !m_settings->value("allow/camera", false).toBool();
    if (askMic || askCamera) {
        const QString what = askMic && askCamera ? tr("a câmera e o microfone") : askMic ? tr("o microfone") : tr("a câmera");
        QWidget *view = QWebEngineView::forPage(this);
        const auto answer = QMessageBox::question(view && view->isVisible() && view->window()->inherits("QMainWindow") ? view : nullptr, tr("Permissão"),
            tr("Permitir que o WhatsApp use %1?\n\nO Zapinho vai lembrar. Para desfazer, use o menu do ícone na bandeja.").arg(what));
        if (answer != QMessageBox::Yes)
            return p.deny();
        if (askMic)
            m_settings->setValue("allow/microphone", true);
        if (askCamera)
            m_settings->setValue("allow/camera", true);
    }
    p.grant();
}
