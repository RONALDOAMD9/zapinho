// Executado num mundo JavaScript isolado da página. Depende do DOM do WhatsApp Web:
// se ele mudar, é aqui que se ajusta. Nenhum erro resulta em envio para a conversa errada.
(function (job, expected, text) {
  const jobs = (window.__zapinho ??= {});
  const state = (jobs[job] = { done: false, ok: false, error: "" });
  const sleep = ms => new Promise(r => setTimeout(r, ms));
  const norm = s => (s || "").normalize("NFC")
    .replace(/[\u200b-\u200f\u202a-\u202e\u2060-\u2069\ufe0f]/g, "").replace(/\s+/g, " ").trim();
  // Emojis são <img alt="…"> no WhatsApp Web.
  const textOf = n => n.nodeType === 3 ? n.data
    : n.nodeName === "IMG" ? (n.alt || "") : [...n.childNodes].map(textOf).join("");
  const until = async (fn, ms) => {
    for (const end = Date.now() + ms; ; await sleep(80)) {
      const v = fn();
      if (v) return v;
      if (Date.now() > end) return null;
    }
  };
  const header = () => document.querySelector("#main header");
  // O título é o primeiro span com dir="auto"; o subtítulo (participantes) não conta.
  const isOpen = () => {
    const h = header();
    const t = h && (h.querySelector('[data-testid="conversation-info-header-chat-title"]')
      || h.querySelector('span[dir="auto"]'));
    return !!t && norm(expected) !== "" && norm(textOf(t)) === norm(expected);
  };
  const box = () => document.querySelector('#main footer [contenteditable="true"]');
  const draft = () => { const b = box(); return b ? norm(textOf(b)) : ""; };

  (async () => {
    if (!await until(isOpen, 8000)) throw "a conversa não abriu";
    if (text === null) return;
    if (!await until(box, 4000)) throw "esta conversa não aceita mensagens";
    await sleep(250); // o WhatsApp restaura rascunhos logo depois de abrir
    if (draft()) throw "já existe um rascunho nesta conversa";
    if (!isOpen()) throw "a conversa mudou";

    const b = box();
    b.focus();
    document.execCommand("insertText", false, text);
    if (!await until(() => draft() === norm(text), 2000)) throw "não foi possível escrever a mensagem";

    const send = await until(() => {
      const i = document.querySelector('#main footer [data-icon="send"], #main footer [data-icon="wds-ic-send-filled"]');
      return i && (i.closest('button, [role="button"]') || i);
    }, 2000);
    if (!isOpen() || draft() !== norm(text)) throw "a conversa mudou";
    if (send) send.click();
    else box().dispatchEvent(new KeyboardEvent("keydown",
      { key: "Enter", code: "Enter", keyCode: 13, which: 13, bubbles: true, cancelable: true }));
    if (!await until(() => isOpen() && !draft(), 4000)) throw "o WhatsApp não confirmou o envio";
  })().then(() => { state.ok = true; }, e => { state.error = String(e); })
      .finally(() => { state.done = true; });
})
