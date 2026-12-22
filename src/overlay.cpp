#include "overlay.h"
#include <QGuiApplication>
#include <QWidget>
#ifdef HAVE_LAYERSHELL
#include <LayerShellQt/Window>
#endif

void placeOverlay([[maybe_unused]] QWidget *window, [[maybe_unused]] Overlay kind, [[maybe_unused]] QPoint offset)
{
#ifdef HAVE_LAYERSHELL
    if (!QGuiApplication::platformName().startsWith(QLatin1String("wayland")))
        return;
    window->winId();
    using W = LayerShellQt::Window;
    auto *l = W::get(window->windowHandle());
    if (!l)
        return;
    const bool top = kind == Overlay::TopWithKeyboard;
    l->setLayer(W::LayerOverlay);
    const bool corner = kind == Overlay::Corner;
    W::Anchors anchors(top ? W::AnchorTop : W::AnchorBottom);
    if (corner)
        anchors |= W::AnchorRight;
    l->setAnchors(anchors);
    l->setMargins(top ? QMargins(0, 90, 0, 0) : corner ? QMargins(0, 0, offset.x(), offset.y()) : QMargins(0, 0, 0, 24));
    l->setKeyboardInteractivity(top ? W::KeyboardInteractivityExclusive : W::KeyboardInteractivityNone);
    if (!window->isVisible())
        l->setWantsToBeOnActiveScreen(true);
    l->setScope(top ? QStringLiteral("zapinho-reply") : QStringLiteral("zapinho-call"));
#endif
}
