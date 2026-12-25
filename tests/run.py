#!/usr/bin/env python3
"""Teste ponta a ponta, isolado: D-Bus próprio, sem tela, sem rede e sem sua conta.
Uso: tests/run.py [caminho do binário]"""
import json, os, queue, subprocess, sys, tempfile, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

HERE = Path(__file__).resolve().parent
BIN = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else str(HERE.parent / "build/zapinho")
if os.environ.get("ZAPINHO_TEST_BUS") != "1":
    sys.exit(subprocess.call(["dbus-run-session", f"--config-file={HERE}/bus.conf", "--", sys.executable, __file__, BIN],
                             env={**os.environ, "ZAPINHO_TEST_BUS": "1"}))

import dbus, dbus.service
from dbus.mainloop.glib import DBusGMainLoop, threads_init
from gi.repository import GLib

release = "v0.9.0"
commands, events, notes, closes = (queue.Queue() for _ in range(4))
NAME = "org.freedesktop.Notifications"

class Server(dbus.service.Object):
    last = 0
    @dbus.service.method(NAME, out_signature="ssss")
    def GetServerInformation(self): return "quickshell", "teste", "0", "1.2"
    @dbus.service.method(NAME, out_signature="as")
    def GetCapabilities(self): return ["body", "body-markup", "actions", "inline-reply"]
    @dbus.service.method(NAME, in_signature="susssasa{sv}i", out_signature="u")
    def Notify(self, app, rid, icon, summary, body, actions, hints, timeout):
        Server.last += 1
        notes.put(dict(id=Server.last, title=str(summary), body=str(body),
                       actions=[str(a) for a in actions[::2]], hints=hints))
        return dbus.UInt32(Server.last)
    @dbus.service.method(NAME, in_signature="u")
    def CloseNotification(self, i): closes.put(int(i))
    @dbus.service.signal(NAME, signature="us")
    def ActionInvoked(self, i, a): pass
    @dbus.service.signal(NAME, signature="us")
    def NotificationReplied(self, i, t): pass

class Web(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def send(self, body, kind):
        self.send_response(200); self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body))); self.end_headers(); self.wfile.write(body)
    def do_GET(self):
        if self.path == "/next":
            self.send(json.dumps(commands.get()).encode(), "application/json")
        else:
            self.send((HERE / "fake.html").read_bytes(), "text/html; charset=utf-8")
    def do_HEAD(self):
        self.send_response(302); self.send_header("Location", "/releases/tag/" + release)
        self.send_header("Content-Length", "0"); self.end_headers()
    def do_POST(self):
        events.put(json.loads(self.rfile.read(int(self.headers["Content-Length"]))))
        self.send(b"{}", "application/json")

threads_init()
DBusGMainLoop(set_as_default=True)
bus = dbus.SessionBus()
name = dbus.service.BusName(NAME, bus)
server = Server(bus, "/org/freedesktop/Notifications")
loop = GLib.MainLoop()
threading.Thread(target=loop.run, daemon=True).start()
http = ThreadingHTTPServer(("127.0.0.1", 0), Web); http.daemon_threads = True
threading.Thread(target=http.serve_forever, daemon=True).start()

emit = lambda f, *a: GLib.idle_add(lambda: f(*a) and False)
def quiet(q, s=1.5):
    try: item = q.get(timeout=s)
    except queue.Empty: return
    raise AssertionError(f"inesperado: {item}")
def message(id, chat, body="oi", **kw):
    commands.put(dict(id=id, chat=chat, body=body, **kw))
    n = notes.get(timeout=10); assert n["title"] == chat, n
    return n
def check(label): print("ok  ", label, flush=True)

tmp = tempfile.TemporaryDirectory(ignore_cleanup_errors=True)
env = {**os.environ, "QT_QPA_PLATFORM": os.environ.get("ZAPINHO_TEST_PLATFORM", "offscreen"), "QT_QPA_PLATFORMTHEME": "", "QT_STYLE_OVERRIDE": "",
       "XDG_CONFIG_HOME": tmp.name + "/c", "XDG_DATA_HOME": tmp.name + "/d", "XDG_CACHE_HOME": tmp.name + "/k"}
url = f"http://127.0.0.1:{http.server_port}/"
app = subprocess.Popen([BIN, "--minimized", "--test-url", url], env=env)
try:
    e = events.get(timeout=30); assert e == {"type": "ready", "permission": "granted"}, e
    check("página carregada e notificações permitidas")

    n = message("a", "Ana", "1 < 2 & <b>x</b>")
    assert n["body"] == "1 &lt; 2 &amp; &lt;b&gt;x&lt;/b&gt;", n["body"]
    assert {"default", "inline-reply", "read"} <= set(n["actions"]), n["actions"]
    assert n["hints"]["desktop-entry"] == "zapinho"
    w, h, stride, alpha, bits, ch, data = n["hints"]["image-data"]
    assert (bits, ch, len(data)) == (8, 4, stride * h) and bytes(data[:4]) == b"\xff\0\0\xff", (w, h, stride)
    check("notificação com ações, foto e texto escapado")

    emit(server.NotificationReplied, n["id"], 'Olá "Ana" \\ <i> ${x} `ç` 👍')
    assert events.get(timeout=15) == {"type": "sent", "chat": "Ana", "text": 'Olá "Ana" \\ <i> ${x} `ç` 👍'}
    assert closes.get(timeout=5) == n["id"]; quiet(notes, .5)
    check("resposta enviada com a janela oculta")

    n1, n2 = message("b", "Festa 🎉"), message("c", "Bia")
    emit(server.NotificationReplied, n1["id"], "um"); emit(server.NotificationReplied, n2["id"], "dois")
    got = [events.get(timeout=15) for _ in range(2)]
    assert [(g["chat"], g["text"]) for g in got] == [("Festa 🎉", "um"), ("Bia", "dois")], got
    check("duas respostas seguidas, cada uma na sua conversa")

    iface = dbus.Interface(bus.get_object("io.github.zapinho.App", "/"), "io.github.zapinho.App")
    def type_(text):
        for _ in range(100):
            if iface.TestType(text): return
            time.sleep(.05)
        raise AssertionError("a caixinha não abriu")
    n = message("q", "Gil", "Vamos às 20h no lugar de sempre? <b>Leva o violão</b>")
    assert "quick-reply" in n["actions"], n["actions"]
    emit(server.ActionInvoked, n["id"], "quick-reply")
    type_("Fechado, até lá")
    if os.environ.get("ZAPINHO_TEST_HOOK"): subprocess.run(os.environ["ZAPINHO_TEST_HOOK"], shell=True)
    type_("!\n")
    assert events.get(timeout=15) == {"type": "sent", "chat": "Gil", "text": "Fechado, até lá!"}
    quiet(events, .5)
    check("caixinha de resposta rápida")

    n = message("r", "Hugo")
    emit(server.ActionInvoked, n["id"], "quick-reply")
    type_("desisti\x1b"); quiet(events)
    check("Esc cancela sem enviar")

    while not closes.empty(): closes.get()
    n = message("m1", "Pat", deaf=True); emit(server.NotificationReplied, n["id"], "pela lista")
    assert events.get(timeout=15) == {"type": "row", "key": "Pat"}
    assert events.get(timeout=15) == {"type": "sent", "chat": "Pat", "text": "pela lista"}
    check("clique na notificação sem efeito: abre pela lista e envia")
    commands.put({"row": "Rui", "body": "outra coisa", "key": "Rui-1"}); commands.put({"row": "Rui", "body": "chego já", "key": "Rui-2"})
    n = message("m2", "Rui", "chego já", deaf=True, norow=True); emit(server.NotificationReplied, n["id"], "ok")
    assert events.get(timeout=15) == {"type": "row", "key": "Rui-2"}
    assert events.get(timeout=15)["type"] == "sent"
    commands.put({"row": "Sol", "body": "igual", "key": "Sol-1"}); commands.put({"row": "Sol", "body": "igual", "key": "Sol-2"})
    n = message("m3", "Sol", "igual", deaf=True, norow=True); emit(server.NotificationReplied, n["id"], "nada")
    f = notes.get(timeout=20); assert "mais de uma" in f["body"] and "nada" in f["body"], f; quiet(events)
    check("nomes repetidos: escolhe pela mensagem ou não envia")

    n = message("d", "Caio", opens="Outra pessoa")
    emit(server.NotificationReplied, n["id"], "segredo")
    f = notes.get(timeout=20); assert "segredo" in f["body"] and "Caio" in f["title"], f; quiet(events)
    check("conversa errada: nada enviado e o texto é devolvido")

    n = message("e", "Duda", draft="Duda")
    emit(server.NotificationReplied, n["id"], "resposta")
    f = notes.get(timeout=20); assert "rascunho" in f["body"], f; quiet(events)
    check("rascunho existente preservado")
    assert "retry" in f["actions"], f["actions"]
    commands.put({"nodraft": "Duda"}); time.sleep(.3)
    emit(server.ActionInvoked, f["id"], "retry"); emit(server.ActionInvoked, f["id"], "retry")
    assert events.get(timeout=15) == {"type": "sent", "chat": "Duda", "text": "resposta"}
    quiet(events); quiet(notes, .5)
    n = message("e2", "Davi", stuck=True); emit(server.NotificationReplied, n["id"], "talvez")
    f = notes.get(timeout=20); assert "retry" not in f["actions"] and "Confira" in f["body"], f
    check("tentar de novo: envia uma vez só, e não aparece se a mensagem pode já ter saído")

    iface.TestSet("privacy", "1")
    n = message("p1", "Bento", "segredo"); assert n["body"] == "Nova mensagem" and "image-data" in n["hints"], n
    iface.TestSet("privacy", "2")
    commands.put(dict(id="p2", chat="Bento", body="segredo")); n = notes.get(timeout=10)
    assert "Bento" not in str(n) and "segredo" not in str(n) and "image-data" not in n["hints"], n
    emit(server.NotificationReplied, n["id"], "oi, Bento")
    assert events.get(timeout=15) == {"type": "sent", "chat": "Bento", "text": "oi, Bento"}
    commands.put({"call": {"name": "Bento"}}); n = notes.get(timeout=10)
    assert "Bento" not in str(n) and "accept" in n["actions"], n
    commands.put({"call": None}); time.sleep(1)
    commands.put(dict(id="p3", chat="Bento", body="x", draft="Bento")); n = notes.get(timeout=10)
    emit(server.NotificationReplied, n["id"], "segredo"); f = notes.get(timeout=20)
    assert "Bento" not in str(f) and "segredo" not in str(f), f
    iface.TestSet("privacy", "0")
    check("conteúdo oculto: mensagem, chamada e falha, e a resposta vai para a pessoa certa")

    mute = lambda k="", v="": str(iface.TestSet(k, v))
    for item, title in (("Por 1 hora", "Silenciado até"), ("Por 8 horas", "Silenciado até"),
                        ("Até as 8h da manhã", "08:00"), ("Até eu reativar", "Silenciado|")):
        assert title in mute("menu", item), (item, mute())
        time.sleep(1); assert "sem som" in mute(), mute()
        commands.put(dict(id="s", chat="Zeca", body="oi")); quiet(notes, 1)
    commands.put({"call": {"name": "Zeca"}}); n = notes.get(timeout=10); assert "accept" in n["actions"], n
    assert "com som" in mute(); commands.put({"call": None}); time.sleep(1)
    mute("callsWhenMuted", "false"); commands.put({"call": {"name": "Zeca"}, "webBody": "Ligação de voz recebida"})
    quiet(notes, 3); assert "sem som" in mute(); commands.put({"call": None}); time.sleep(1); mute("callsWhenMuted", "true")
    assert "Silenciar" in mute("menu", "Reativar agora")
    mute("silentUntil", str(int(time.time()) + 3)); commands.put(dict(id="s1", chat="Zeca", body="oi")); quiet(notes, 1)
    time.sleep(3); message("s2", "Zeca"); assert "Silenciar" in mute() and "com som" in mute(), mute()
    mute("check"); quiet(notes, 1)  # versão antiga: nada a avisar
    release = "v99.1.0"; mute("check"); n = notes.get(timeout=5)
    assert "99.1.0" in n["title"] and "news" in n["actions"], n
    mute("check"); quiet(notes, 1); release = "<b>x</b>"; mute("check"); quiet(notes, 1)
    check("aviso de nova versão: uma vez por versão")
    check("silenciar por tempo: volta sozinho, e as chamadas passam se permitido")

    n = message("f", "Eva")
    emit(server.ActionInvoked, n["id"], "read")
    assert events.get(timeout=15) == {"type": "read", "chat": "Eva"}
    check("marcar como lida")

    while not closes.empty(): closes.get()
    n = message("g", "Fabi"); commands.put({"closeId": "g"})
    assert closes.get(timeout=5) == n["id"]
    check("lida no celular: a notificação some")

    def bar(button=""):
        return str(iface.TestCallBar(button))
    def wait(cond, what):
        for _ in range(100):
            if cond(): return
            time.sleep(.05)
        raise AssertionError(what)
    def ring(name, video=False):
        # Página animada e visível derruba o Qt WebEngine na plataforma "offscreen".
        commands.put({"call": {"name": name, "video": video, "cam": video, "webgl": env["QT_QPA_PLATFORM"] != "offscreen"}})
        n = notes.get(timeout=10); assert n["title"] == name and n["hints"]["urgency"] == 2, n
        return n
    while not closes.empty(): closes.get()
    n = ring("Ivo"); assert n["actions"] == ["default", "decline", "accept"], n["actions"]
    assert bar() == ""
    emit(server.ActionInvoked, n["id"], "accept")
    assert events.get(timeout=5) == {"type": "accept", "name": "Ivo", "cam": False}
    assert closes.get(timeout=5) == n["id"]
    wait(lambda: "Mudo" in bar(), "a barrinha não apareceu")
    check("chamada de voz atendida pela notificação, com a janela oculta")
    bar("Mudo"); assert events.get(timeout=5) == {"type": "mute"}
    wait(lambda: "Ativar microfone" in bar(), "o mudo não apareceu na barrinha")
    if os.environ.get("ZAPINHO_TEST_HOOK2"): subprocess.run(os.environ["ZAPINHO_TEST_HOOK2"], shell=True)
    bar("Ativar microfone"); assert events.get(timeout=5) == {"type": "unmute"}
    wait(lambda: "Mudo" in bar(), "o microfone não voltou")
    bar("Desligar"); assert events.get(timeout=5) == {"type": "hangup", "name": "Ivo"}
    wait(lambda: bar() == "", "a barrinha não sumiu")
    check("barrinha: mudo, microfone e desligar")

    for first in (True, False):
        commands.put({"call": {"name": "Nina"}, "webBody": "Ligação de voz recebida", "webFirst": first})
        n = notes.get(timeout=10); assert "accept" in n["actions"], n
        assert "image-data" in n["hints"], "sem foto"
        quiet(notes, 3); commands.put({"call": None}); assert closes.get(timeout=5) == n["id"]
    n = message("t", "Otto", "Ligação de voz recebida"); assert "quick-reply" in n["actions"]
    n = message("u", "Otto", "Ligação de voz perdida"); assert "quick-reply" in n["actions"]
    check("uma só notificação por chamada, com a foto; as demais continuam aparecendo")

    if env["QT_QPA_PLATFORM"] == "offscreen":
        print("--   vídeo pulado: rode com ZAPINHO_TEST_PLATFORM=wayland", flush=True)
    else:
        n = ring("Júlia", True); assert n["actions"] == ["default", "decline", "accept-audio", "accept"], n["actions"]
        emit(server.ActionInvoked, n["id"], "accept-audio")
        assert events.get(timeout=5) == {"type": "accept", "name": "Júlia", "cam": False}
        opened, shut = {"type": "mini", "open": True, "full": True, "small": True}, {"type": "mini", "open": False}
        assert events.get(timeout=8) == opened
        if os.environ.get("ZAPINHO_TEST_HOOK3"): subprocess.run(os.environ["ZAPINHO_TEST_HOOK3"], shell=True)
        bar("Ocultar"); assert events.get(timeout=5) == shut
        wait(lambda: "Ver vídeo" in bar(), "a barrinha não apareceu")
        bar("Ver vídeo"); assert events.get(timeout=8) == opened
        bar("Ocultar"); assert events.get(timeout=5) == shut
        wait(lambda: "Desligar" in bar(), "a barrinha não voltou")
        for i in range(int(os.environ.get("ZAPINHO_TEST_SWAPS", "3"))):  # trocas rápidas já derrubaram o app
            bar("Ver vídeo"); wait(lambda: "Ocultar" in bar(), f"a janelinha não voltou (troca {i})")
            bar("Ocultar"); wait(lambda: "Ver vídeo" in bar(), f"a barrinha não voltou (troca {i})")
        while True:
            try: events.get(timeout=1)
            except queue.Empty: break
        bar("Desligar"); assert events.get(timeout=5)["type"] == "hangup"
        check("janelinha de vídeo: abre, oculta e volta")
        n = ring("Júlia", True); emit(server.ActionInvoked, n["id"], "accept")
        assert events.get(timeout=5) == {"type": "accept", "name": "Júlia", "cam": True}
        assert events.get(timeout=8) == opened
        commands.put({"call": None})
        wait(lambda: bar() == "", "a janelinha não sumiu no fim da chamada")
        while True:
            try: events.get(timeout=1)
            except queue.Empty: break
        check("chamada de vídeo: só áudio desliga a câmera antes de atender")

    n = ring("Léo"); emit(server.ActionInvoked, n["id"], "decline")
    assert events.get(timeout=5) == {"type": "decline", "name": "Léo"}
    n = ring("Mia"); quiet(notes); commands.put({"call": None})
    while closes.get(timeout=5) != n["id"]: pass  # antes podem vir as de chamadas anteriores
    quiet(events, .5)
    check("recusar, e a notificação some quando param de ligar")

    assert subprocess.run([BIN, "--toggle"], env=env, timeout=10).returncode == 0
    assert app.poll() is None
    check("instância única")
    dbus.Interface(bus.get_object("io.github.zapinho.App", "/"), "io.github.zapinho.App").Quit()
    assert app.wait(timeout=10) == 0, app.returncode
    check("encerramento limpo")
    print("TUDO CERTO")
finally:
    if app.poll() is None: app.kill()
    sys.stdout.flush()
