/* RT-950 App Store - a static page over catalog.json (built by tools/build_catalog.py from the uploaded packages). */
"use strict";
const $ = (s, e = document) => e.querySelector(s);
const esc = s => String(s ?? "").replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
const view = $("#view");

/* the GitHub repository behind this page: https://<owner>.github.io/<repo>/ */
const REPO = (() => {
  const m = location.hostname.match(/^([^.]+)\.github\.io$/);
  const repo = location.pathname.split("/").filter(Boolean)[0];
  return m && repo ? `${m[1]}/${repo}` : (document.documentElement.dataset.repo || "");
})();
const GH = REPO ? `https://github.com/${REPO}` : "#";
$("#repo").href = GH;
const UPLOAD = REPO ? `${GH}/issues/new?template=upload-app.yml` : "#";

const CAT_LABEL = { radio: "Radio", digital: "Digital modes", aprs: "APRS", satellite: "Satellite", gps: "GPS", tools: "Tools", utility: "Utility",
  game: "Games", emulator: "Emulators", skin: "Skins", input: "Input", audio: "Audio", logging: "Logging", emergency: "Emergency",
  learning: "Learning", system: "System" };
const PERM = { tx: ["Transmits", "can key the transmitter (only when you press a key for it)"], radio: ["Radio", "tunes the receiver"],
  chwrite: ["Channels", "writes memory channels"], gps: ["GPS", "reads the position / your call sign"], uart: ["Serial", "uses a serial port"],
  xram: ["Extra RAM", "uses the large RAM"], bcast: ["Broadcast RX", "uses the Si4732 broadcast receiver"], audio: ["Audio", "plays or records sound"] };
const KIND = { app: "App", skin: "Skin (look of the radio)", resident: "Resident service", keyboard: "Keyboard", popup: "Popup" };

let CAT = null, state = { cat: "all", sort: "new", q: "" };

const days = iso => (Date.now() - Date.parse(iso)) / 864e5;
const ago = iso => { const d = days(iso); return d < 1 ? "today" : d < 2 ? "yesterday" : d < 30 ? `${Math.floor(d)} days ago` : new Date(iso).toISOString().slice(0, 10); };
const kb = n => `${Math.ceil(n / 1024)} KB`;
/* the header line is cut at 64 bytes: then the first sentence of the long description reads better */
const summary = a => {
  if (a.desc.length < 60 || !a.about) return a.desc;
  const m = a.about.match(/^(.{20,170}?[.!?:])(\s|$)/);
  return m ? m[1] : a.about.slice(0, 150) + "…";
};
const badge = a => days(a.created) < 21 ? '<span class="badge">NEW</span>' : days(a.updated) < 14 ? '<span class="badge upd">UPDATED</span>' : "";

async function load() {
  try {
    const r = await fetch("catalog.json", { cache: "no-cache" });
    CAT = await r.json();
  } catch (e) { CAT = { apps: [] }; }
  route();
}

function match(a) {
  if (state.cat !== "all" && !a.categories.includes(state.cat)) return false;
  const q = state.q.trim().toLowerCase();
  if (!q) return true;
  return [a.name, a.desc, a.about, a.author, a.owner, ...a.categories, ...a.entries].join(" ").toLowerCase().includes(q);
}

function card(a) {
  const shot = a.shots[0] ? `<div class="shot" style="background-image:url('${esc(a.shots[0])}')"></div>` : "";
  return `<a class="card" href="#/app/${esc(a.slug)}">${badge(a)}
    <div class="head"><img src="${esc(a.icon)}" alt="">
      <div><h3>${esc(a.name)}</h3><div class="sub">${esc(a.version)} · ${esc(a.author || a.owner)} · ${kb(a.size)}</div></div></div>
    <p>${esc(summary(a))}</p>${shot}
    <div class="tags">${a.categories.map(c => `<span class="tag">${esc(CAT_LABEL[c] || c)}</span>`).join("")}<span class="tag">${esc(ago(a.updated))}</span></div></a>`;
}

function home() {
  const apps = CAT.apps;
  const counts = {}; apps.forEach(a => a.categories.forEach(c => counts[c] = (counts[c] || 0) + 1));
  const cats = CAT.categories ? CAT.categories.filter(c => counts[c]) : Object.keys(counts);
  let list = apps.filter(match);
  if (state.sort === "name") list = [...list].sort((a, b) => a.name.localeCompare(b.name));
  else if (state.sort === "size") list = [...list].sort((a, b) => a.size - b.size);
  else if (state.sort === "added") list = [...list].sort((a, b) => b.created.localeCompare(a.created));
  const latest = [...apps].sort((a, b) => b.updated.localeCompare(a.updated)).slice(0, 10);
  const searching = state.q.trim() !== "" || state.cat !== "all";
  view.innerHTML = `
    ${searching ? "" : `<section class="hero">
      <div><h1>Apps for your <em>RT-950 Pro</em></h1>
        <p>Made by hams for the CEC Dock firmware: digital modes, satellites, CW, scanners, skins, tools. Look around, see what is new,
           install with one click in the CEC RT-950 Manager - or share your own app.</p>
        <div class="stats"><div><b>${apps.length}</b>apps</div><div><b>${new Set(apps.map(a => a.owner)).size}</b>developers</div>
          <div><b>${apps.length ? ago(latest[0].updated) : "-"}</b>last update</div></div></div>
      <div class="howto"><h3>Install an app</h3><ol>
        <li>Open the <b>CEC RT-950 Manager</b>, connect the radio</li>
        <li><b>Apps</b> page: switch the catalogue to <b>App Store</b></li>
        <li>Pick an app, <b>Install on the radio</b></li></ol>
        <p class="note" style="margin:10px 0 0">Or download the .cpk here and add it to the Manager with <b>Add files…</b></p></div>
    </section>
    <h2 class="sec">New &amp; updated <small>check back often</small></h2>
    <div class="strip">${latest.map(a => `<a class="mini" href="#/app/${esc(a.slug)}"><img src="${esc(a.icon)}" alt="">
      <div><b>${esc(a.name)} ${esc(a.version)}</b><span>${esc(ago(a.updated))}</span></div></a>`).join("")}</div>`}
    <h2 class="sec">${searching ? `${list.length} app${list.length === 1 ? "" : "s"}` : "All apps"}</h2>
    <div class="bar">
      <button class="chip ${state.cat === "all" ? "on" : ""}" data-cat="all">All<i>${apps.length}</i></button>
      ${cats.map(c => `<button class="chip ${state.cat === c ? "on" : ""}" data-cat="${esc(c)}">${esc(CAT_LABEL[c] || c)}<i>${counts[c]}</i></button>`).join("")}
      <select id="sort" aria-label="Sort">
        <option value="new">Recently updated</option><option value="added">Newest apps</option><option value="name">Name</option><option value="size">Size</option></select>
    </div>
    ${list.length ? `<div class="grid">${list.map(card).join("")}</div>` : `<div class="empty">No app matches. <a href="#/upload">Make one?</a></div>`}`;
  $("#sort").value = state.sort;
  $("#sort").onchange = e => { state.sort = e.target.value; home(); };
  view.querySelectorAll("[data-cat]").forEach(b => b.onclick = () => { state.cat = b.dataset.cat; home(); });
}

function detail(slug) {
  const a = CAT.apps.find(x => x.slug === slug);
  if (!a) { view.innerHTML = `<a class="back" href="#/">← All apps</a><div class="empty">This app is not in the store (any more).</div>`; return; }
  document.title = `${a.name} - RT-950 App Store`;
  const perms = a.perms.length ? a.perms.map(p => `<span class="perm ${p === "tx" ? "tx" : ""}" title="${esc((PERM[p] || [p, ""])[1])}">${esc((PERM[p] || [p])[0])}</span>`).join("") : '<span class="note">nothing special</span>';
  view.innerHTML = `<a class="back" href="#/">← All apps</a>
    <div class="detail"><div>
      <div class="dhead"><img src="${esc(a.icon)}" alt=""><div>
        <h1>${esc(a.name)}</h1><div class="sub">${esc(a.version)} · by ${esc(a.author || a.owner)} · ${esc(KIND[a.kind] || a.kind)}</div>
        <div class="tags" style="margin-top:8px">${a.categories.map(c => `<a class="tag" href="#/" data-goto="${esc(c)}">${esc(CAT_LABEL[c] || c)}</a>`).join("")}</div>
        <p class="lead">${esc(summary(a))}</p></div></div>
      ${a.shots.length ? `<div class="panel"><h3>Screenshots</h3><div class="shots">${a.shots.map(s => `<img src="${esc(s)}" alt="screenshot" loading="lazy">`).join("")}</div></div>` : ""}
      <div class="panel"><h3>About</h3><p class="about">${esc(a.about)}</p></div>
      ${a.notes ? `<div class="panel"><h3>What's new in ${esc(a.version)}</h3><p class="about">${esc(a.notes)}</p></div>` : ""}
      <div class="panel"><h3>Versions</h3><ul class="vers">${a.versions.map(v => `<li><b>${esc(v.version)}</b> · ${esc(v.published.slice(0, 10))} ·
        <a href="${esc(v.cpk)}" download>download</a>${v.notes ? `<div class="n">${esc(v.notes)}</div>` : ""}</li>`).join("")}</ul></div>
    </div><aside>
      <div class="panel dl"><a class="btn big" href="${esc(a.cpk)}" download>Download ${esc(a.name)} ${esc(a.version)}</a>
        <p class="note">Easiest: in the <b>CEC RT-950 Manager</b>, Apps → catalogue <b>App Store</b> → ${esc(a.name)} → Install on the radio.
          Or download the .cpk and use <b>Add files…</b> in the Manager.</p>
        <div class="hash">SHA-256 ${esc(a.sha256)}</div></div>
      <div class="panel"><h3>Details</h3><dl class="facts">
        <dt>Menu</dt><dd>${esc(a.entries.join(", ") || "-")}</dd>
        <dt>Size</dt><dd>${kb(a.size)}${a.data_kb ? ` + ${a.data_kb} KB data` : ""}</dd>
        <dt>Built</dt><dd>${esc(a.date || "-")}</dd>
        <dt>Updated</dt><dd>${esc(ago(a.updated))}</dd>
        <dt>Developer</dt><dd><a href="https://github.com/${esc(a.owner)}">@${esc(a.owner)}</a></dd>
        ${a.source ? `<dt>Source</dt><dd><a href="${esc(a.source)}">${esc(a.source.replace(/^https?:\/\//, ""))}</a></dd>` : ""}
        <dt>Needs</dt><dd>CEC Dock firmware (API ${esc(a.api)})</dd></dl></div>
      <div class="panel"><h3>Uses</h3>${perms}</div>
      <div class="panel"><p class="note" style="margin:0">A problem with this app? <a href="${GH}/issues/new?title=${encodeURIComponent(`[Report] ${a.name} ${a.version}`)}">Tell us</a></p></div>
    </aside></div>`;
  view.querySelectorAll(".shots img").forEach(i => i.onclick = () => { const lb = $("#lightbox"); $("img", lb).src = i.src; lb.hidden = false; });
  view.querySelectorAll("[data-goto]").forEach(t => t.onclick = () => { state.cat = t.dataset.goto; state.q = ""; $("#q").value = ""; });
  window.scrollTo(0, 0);
}

function upload() {
  document.title = "Upload an app - RT-950 App Store";
  view.innerHTML = `<a class="back" href="#/">← All apps</a>
    <h1 style="margin:0 0 6px">Upload your app</h1>
    <p class="note" style="font-size:15px;margin:0 0 20px">Anyone with a free GitHub account can publish. The name, version, category, icon, permissions and
      description are read from your package - you only attach the file and some screenshots. It is online a minute later.</p>
    <div class="steps">
      <div class="step"><h3>Build your package</h3><p>With the CEC Dock SDK: <code>make</code> gives <code>build/yourapp.cpk</code>.
        In <code>package.json</code> set <code>"categories"</code> (they decide where your app is listed), a <code>"desc"</code> line and a long
        <code>"description"</code> (40-1000 bytes: what it does, for whom, how to use it). Raise <code>"version"</code> for every update.</p></div>
      <div class="step"><h3>Zip it</h3><p>GitHub takes no .cpk attachments: put the .cpk into a .zip (right-click → Send to → Compressed folder).</p></div>
      <div class="step"><h3>Take screenshots</h3><p>PNG pictures of your app on the radio or the emulator (the SDK's <code>emu_screenshot</code>,
        docktest's <code>screenshot</code> step). Up to 6, the first one is shown on the app's card.</p></div>
      <div class="step"><h3>Open the upload form</h3><p>Drop the .zip and the screenshots into the form and submit. A robot checks the package (format, size,
        CRC, the radio's slot limits) and publishes it, or tells you what to fix in a comment.</p>
        <p style="margin-top:12px"><a class="btn big amb" href="${UPLOAD}">Open the upload form on GitHub</a></p></div>
    </div>
    <div class="panel" style="margin-top:20px"><h3>Rules</h3><ul class="note" style="margin:0;padding-left:18px">
      <li>An app belongs to the account that uploaded it first: only that account can publish new versions (same package name).</li>
      <li>Up to 128 KB a package (the radio's limit), 3 MB a screenshot.</li>
      <li>Main-screen / radio / recorder system packages come with the Manager and are not taken.</li>
      <li>Apps that transmit must do so only when the user presses a key for it. Harmful or broken apps are removed.</li></ul></div>`;
}

function about() {
  view.innerHTML = `<a class="back" href="#/">← All apps</a><div class="panel"><h3>About this store</h3><p class="about">The RT-950 App Store lists apps for the RT-950 Pro radio with the CEC Dock firmware. It is a GitHub repository: every upload is an issue, a GitHub Action checks the package and adds it, and this page reads the resulting catalog.json - so is the CEC RT-950 Manager, which installs the apps on the radio.

Nothing here is sold. Apps are checked automatically for their format, but not reviewed: install what you trust.

New apps as a feed: feed.xml (RSS / Atom readers).</p></div>`;
}

function route() {
  if (!CAT) return;
  document.title = "RT-950 App Store";
  const h = location.hash.replace(/^#\/?/, "");
  if (h.startsWith("app/")) detail(decodeURIComponent(h.slice(4)));
  else if (h === "upload") upload();
  else if (h === "about") about();
  else home();
}

window.addEventListener("hashchange", route);
$("#q").addEventListener("input", e => {
  state.q = e.target.value;
  if (location.hash && location.hash !== "#/") location.hash = "#/"; else home();
});
$("#lightbox").onclick = () => { $("#lightbox").hidden = true; };
document.addEventListener("keydown", e => { if (e.key === "Escape") $("#lightbox").hidden = true; });
load();
