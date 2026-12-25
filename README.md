# Zapinho

Cliente não oficial do WhatsApp para Linux: o WhatsApp Web numa janela própria,
com ícone na bandeja e notificações que aceitam resposta. C++ e Qt WebEngine.

## Instalar no Arch, CachyOS e derivados

Adicione o repositório do Zapinho ao `pacman` e instale:

    printf '\n[zapinho]\nSigLevel = Optional\nServer = https://github.com/RONALDOAMD9/zapinho/releases/latest/download\n' | sudo tee -a /etc/pacman.conf
    sudo pacman -Syu zapinho

A partir daí ele é atualizado junto com o sistema. Depois de atualizar, feche e abra o Zapinho.

Os pacotes são montados pelo GitHub Actions a partir deste código e baixados por HTTPS, mas não são
assinados; por isso o `SigLevel = Optional`, que vale só para este repositório.

Para remover: `sudo pacman -Rs zapinho`, e apague o bloco `[zapinho]` de `/etc/pacman.conf`.

## Instalar pelo código, em outras distribuições

    ./install.sh

Instala só para o seu usuário. Requer Qt 6.8 ou mais novo com `qt6-webengine` e `qt6-svg`, `cmake` e um compilador C++20; `layer-shell-qt` é recomendado no Wayland. Para remover: `./uninstall.sh`.

## Uso

- Fechar a janela mantém o app na bandeja. Para encerrar: **Sair** no menu do ícone, ou Ctrl+Q.
- Clique no ícone: mostra ou oculta. O número vermelho são as conversas não lidas.
- Menu do ícone: iniciar com o sistema e as opções abaixo.
- **Silenciar notificações**, no menu do ícone: por 1 hora, 8 horas, até as 8h ou até reativar. Chamadas continuam avisando, a menos que você desmarque essa opção.
- **Conteúdo das notificações**, no menu do ícone: mostrar tudo, só o nome, ou ocultar nome e mensagem.
- Se uma resposta falhar, a notificação oferece **Tentar de novo**, exceto quando a mensagem pode já ter saído.
- **Avisar de nova versão**, no menu do ícone: consulta o GitHub uma vez por dia, sem enviar dados seus.
- **Sobre o Zapinho**, no menu do ícone, mostra a versão (`zapinho --version` também).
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


## Publicar uma versão

Mude a versão em `CMakeLists.txt` e `packaging/PKGBUILD` e envie uma tag anotada `vX.Y.Z`: a mensagem
da tag vira as novidades, e o GitHub Actions monta e publica o pacote.
