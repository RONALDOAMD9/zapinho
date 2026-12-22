// Lê e aciona a tela de chamada do WhatsApp Web. Usa ícones e data-testid, que não mudam com o idioma.
// Sem comando devolve o estado; com comando só age se ainda for a mesma chamada.
(function (cmd, expected) {
  // "mini": o painel da chamada ocupa a página inteira, por cima de tudo (popover = camada superior,
  // imune a transform/overflow dos ancestrais). "unmini" desfaz.
  const FULL = { position: "fixed", inset: "0", width: "100vw", height: "100vh", "max-width": "none", "max-height": "none",
                 "min-width": "0", "min-height": "0", "box-sizing": "border-box", padding: "0", margin: "0", border: "0", transform: "none", "border-radius": "0" };
  const restore = e => {
    try { e.hidePopover(); } catch {}
    e.removeAttribute("popover"); e.removeAttribute("data-zapinho-mini");
    e.style.cssText = e.__zapinhoStyle || ""; delete e.__zapinhoStyle;
  };
  const minis = [...document.querySelectorAll("[data-zapinho-mini]")];
  if (cmd === "unmini") { minis.forEach(restore); return true; }
  const box = document.querySelector('[data-testid^="voip-container-"]');
  if (!box) return null;
  const icon = (root, name) => {
    const t = [...root.querySelectorAll("button svg title")].find(t => t.textContent === name && !t.closest("[data-testid$=split-button]"));
    return t && t.closest("button");
  };
  let root = box;
  while (root && !icon(root, "ic-call-end-filled")) root = root.parentElement;
  if (!root || root === document.body) return null;
  const textOf = n => n.nodeType === 3 ? n.data : n.nodeName === "IMG" ? (n.alt || "") : [...n.childNodes].map(textOf).join("");
  const get = id => root.querySelector(`[data-testid="${id}"]`);
  const text = id => { const e = get(id); return e ? textOf(e).trim() : ""; };
  const end = icon(root, "ic-call-end-filled");
  const voice = icon(root, "ic-call-filled"), video = icon(root, "ic-videocam-filled");
  const accept = voice || video;
  const s = {
    incoming: !!accept, video: accept ? !!video : box.dataset.testid === "voip-container-video-call",
    name: text("voip-call-participant-info-name") || text("voip-call-header-name"),
    status: text("voip-call-timer") || text("voip-call-participant-info-call-state-text"),
    muted: !!get("mic-unmute"), camera: !!get("camera-turn-off"),
  };
  if (!cmd) return s;
  if (cmd === "mini") {
    minis.filter(e => e !== root).forEach(restore);
    if (!root.hasAttribute("data-zapinho-mini")) {
      root.__zapinhoStyle = root.style.cssText;
      // O modo popover traz cores próprias do navegador; mantém as da página.
      const look = getComputedStyle(root), { color, backgroundColor } = look;
      root.style.color = color;
      root.style.backgroundColor = backgroundColor === "rgba(0, 0, 0, 0)" ? "#161717" : backgroundColor;
      root.setAttribute("data-zapinho-mini", ""); root.setAttribute("popover", "manual");
    }
    for (const [k, v] of Object.entries(FULL)) root.style.setProperty(k, v, "important");
    try { if (!root.matches(":popover-open")) root.showPopover(); } catch { restore(root); return false; }
    const r = root.getBoundingClientRect();
    return Math.abs(r.x) < 3 && Math.abs(r.y) < 3 && Math.abs(r.width - innerWidth) < 20 && Math.abs(r.height - innerHeight) < 20;
  }
  if (s.name !== expected) return false;
  const target = { accept, decline: accept && end, hangup: !accept && end, mute: get("mic-mute"), unmute: get("mic-unmute"),
                   "camera-off": get("camera-turn-off"), "camera-on": get("camera-turn-on") }[cmd];
  if (!target || target.getAttribute("aria-disabled") === "true") return false;
  target.click();
  return true;
})
