#pragma once
#include <QPoint>
class QWidget;
enum class Overlay {
    TopWithKeyboard, // recebe o teclado ao abrir
    Bottom,          // nunca tira o foco do que você está fazendo
    Corner,          // idem; `offset` a partir do canto inferior direito
};
// No Wayland, prende a janela sobre as demais; em outros ambientes não faz nada.
void placeOverlay(QWidget *window, Overlay kind, QPoint offset = {});
