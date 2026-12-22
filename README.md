# Zapinho

Cliente não oficial do WhatsApp para Linux: o WhatsApp Web numa janela própria,
com ícone na bandeja e notificações que aceitam resposta. C++ e Qt WebEngine.

## Instalar

    ./install.sh

Requer `qt6-webengine`, `qt6-svg`, `cmake` e `gcc`; `layer-shell-qt` é recomendado no Wayland. Para remover: `./uninstall.sh`.

## Uso

- Fechar a janela mantém o app na bandeja. Para encerrar: **Sair** no menu do ícone, ou Ctrl+Q.
- Clique no ícone: mostra ou oculta. O número vermelho são as conversas não lidas.
- Menu do ícone: silenciar notificações e iniciar com o sistema.
- `zapinho --toggle` mostra ou oculta a janela; útil num atalho de teclado.
- Ctrl+R recarrega a página.

## Respostas pela notificação

Se o seu desktop desenha o campo de resposta na notificação, ele é usado. Se não, o botão
**Responder** abre uma caixinha sobre a tela: Enter envia, Esc cancela.

A resposta só é enviada se o título da conversa aberta for igual ao da notificação e não
houver rascunho nela. Se algo falhar, uma nova notificação devolve o seu texto.

Essa parte depende da estrutura da página do WhatsApp Web. Se ele mudar e as
respostas pararem, o ajuste é em `src/chat.js`.

## Chamadas

A notificação traz **Recusar** e **Atender** (em vídeo: **Só áudio** ou **Com vídeo**). Durante a
chamada, se a janela não estiver em foco, uma barrinha oferece mudo, câmera, abrir e desligar.
Com vídeo, uma janelinha mostra a chamada; arraste-a pelo título.
A permissão de microfone e câmera é lembrada; para desfazer, use o menu do ícone na bandeja.
Se o WhatsApp mudar a tela de chamada, o ajuste é em `src/call.js`.

## Testes

    cmake -B build && cmake --build build && tests/run.py

Com `ZAPINHO_TEST_PLATFORM=wayland` os testes usam a tela e incluem as chamadas de vídeo.
Usam uma página falsa e um D-Bus próprio, sem tocar na sua conta. Requerem `python-dbus` e `python-gobject`.
