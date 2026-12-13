#pragma once

// Leem's Market, Games and Wallet pages: put into LEEM_PAGE where it says <!--LEEM_MORE--> (leem.cpp's Page). Several
// raw strings: MSVC takes at most ~16 KB in one.
inline constexpr const char* LEEM_PAGE_MORE = R"LEEMMORE1(<style>
.wallet { cursor: pointer; }
.wallet:hover b { color: #c2f02a; }
.subtabs { display: flex; gap: 0; margin: 4px 0 16px; border-bottom: 1px solid var(--panel-line); }
.subtabs span { padding: 10px 18px; cursor: pointer; color: var(--dim); font-size: 13px; letter-spacing: 1px; text-transform: uppercase; border-bottom: 2px solid transparent; margin-bottom: -1px; transition: color .15s, border-color .15s; }
.subtabs span:hover { color: var(--white); }
.subtabs span.on { color: var(--white); border-bottom-color: var(--link); }
.card .acts { display: flex; gap: 6px; margin-top: 8px; }
.mini { height: 26px; padding: 0 10px; font-size: 12px; }
.listbox { display: none; margin-top: 8px; gap: 6px; align-items: center; }
.card.listing .listbox { display: flex; }
.listbox input, .betrow input, .betrow select { height: 26px; background: rgba(0, 0, 0, 0.35); border: 1px solid var(--panel-line); color: var(--white); padding: 0 8px; font: inherit; font-size: 13px; border-radius: 2px; }
.listbox input { width: 100%; min-width: 0; }
.tag { position: absolute; top: 8px; left: 8px; z-index: 1; font-size: 10px; padding: 2px 6px; background: rgba(102, 192, 244, 0.3); color: var(--white); text-transform: uppercase; letter-spacing: 1px; }
.hint { color: var(--faint); font-size: 12px; margin: -6px 0 14px; }
.lrow { display: flex; align-items: flex-start; gap: 14px; padding: 12px 0 12px 12px; border-top: 1px solid var(--panel-line); border-left: 3px solid var(--rarity, #4b5a69); }
.lrow .what { flex: 1; min-width: 0; }
.lrow .name { color: var(--white); }
.lrow .meta { color: var(--dim); font-size: 12px; margin-top: 3px; }
.lrow .st { font-size: 12px; margin-top: 4px; color: var(--dim); }
.lrow .st.sold { color: #a4d007; }
.offer .btn { flex: none; }
.offer { background: rgba(164, 208, 7, 0.08); border-left: 3px solid #a4d007; padding: 8px 10px; margin-top: 8px; font-size: 13px; display: flex; align-items: center; gap: 10px; flex-wrap: wrap; }
.games { display: grid; grid-template-columns: 220px minmax(0, 1fr); gap: 18px; align-items: start; }
.gamelist .g { padding: 14px 16px; background: var(--panel); border-left: 3px solid transparent; margin-bottom: 8px; cursor: pointer; transition: background .15s, border-color .15s; }
.gamelist .g:hover { background: rgba(255, 255, 255, 0.05); }
.gamelist .g.on { border-left-color: var(--link); background: rgba(102, 192, 244, 0.1); }
.gamelist .g b { display: block; color: var(--white); font-weight: 400; font-size: 16px; }
.gamelist .g span { font-size: 12px; color: var(--dim); }
.betrow { display: flex; gap: 8px; align-items: center; flex-wrap: wrap; margin-bottom: 14px; }
.betrow input, .betrow select { height: 36px; font-size: 15px; }
.betrow input { width: 140px; }
.betrow .label { color: var(--dim); font-size: 12px; text-transform: uppercase; letter-spacing: 1px; }
.gbal { margin-left: auto; color: var(--dim); font-size: 13px; }
.gbal b { color: #a4d007; font-weight: 400; }
.stage { position: relative; height: 300px; background: radial-gradient(ellipse at 50% 110%, rgba(102, 192, 244, 0.14), rgba(0, 0, 0, 0.28)); border: 1px solid var(--panel-line); overflow: hidden; }
.stage canvas { position: absolute; inset: 0; width: 100%; height: 100%; }
.big { position: absolute; left: 0; right: 0; top: 34%; text-align: center; font-size: 58px; color: var(--white); font-weight: 300; text-shadow: 0 4px 24px rgba(0, 0, 0, 0.55); pointer-events: none; }
.big small { display: block; font-size: 13px; color: var(--dim); letter-spacing: 2px; text-transform: uppercase; margin-top: 4px; }
.big.crashed { color: var(--red); }
.big.won { color: #a4d007; }
.hist { display: flex; gap: 6px; flex-wrap: wrap; margin-top: 12px; min-height: 22px; }
.hist span { padding: 3px 9px; font-size: 12px; background: rgba(0, 0, 0, 0.3); border-radius: 2px; }
.hist .lo { color: var(--red); }
.hist .hi { color: #a4d007; }
.coinwrap { perspective: 900px; height: 220px; display: flex; align-items: center; justify-content: center; }
.coin { width: 150px; height: 150px; position: relative; transform-style: preserve-3d; transition: transform 1.5s cubic-bezier(.15, .8, .2, 1); }
.coin div { position: absolute; inset: 0; border-radius: 50%; display: flex; align-items: center; justify-content: center; font-size: 38px; font-weight: 700; letter-spacing: 1px; backface-visibility: hidden; box-shadow: inset 0 0 0 7px rgba(255, 255, 255, 0.18), 0 12px 32px rgba(0, 0, 0, 0.45); }
.coin .ft { background: radial-gradient(circle at 35% 30%, #f6cf6a, #b07d1c); color: #3b2a06; }
.coin .fct { background: radial-gradient(circle at 35% 30%, #8fd3fb, #1a6fb0); color: #06223b; transform: rotateY(180deg); }
.sides { display: flex; gap: 10px; justify-content: center; margin: 6px 0 16px; }
.side { padding: 9px 22px; border: 1px solid var(--panel-line); cursor: pointer; user-select: none; background: rgba(0, 0, 0, 0.2); transition: background .15s, border-color .15s; }
.side.on { border-color: var(--link); background: rgba(102, 192, 244, 0.18); color: var(--white); }
.gres { text-align: center; min-height: 22px; margin: 12px 0 0; color: var(--dim); }
.gres.win { color: #a4d007; }
.gres.lose { color: var(--red); }
.mgrid { display: grid; grid-template-columns: repeat(5, 1fr); gap: 8px; max-width: 380px; margin: 8px auto 0; }
.cell { aspect-ratio: 1; background: linear-gradient(180deg, rgba(255, 255, 255, 0.09), rgba(0, 0, 0, 0.22)); border: 1px solid var(--panel-line); border-radius: 3px; cursor: pointer; display: flex; align-items: center; justify-content: center; transition: transform .12s, background .2s, border-color .2s; }
.cell svg { width: 56%; height: 56%; }
.cell:hover:not(.open):not(.off) { transform: translateY(-2px); border-color: rgba(255, 255, 255, 0.28); }
.cell.off { cursor: default; opacity: 0.6; }
.cell.open { cursor: default; animation: pop .25s ease-out; }
.cell.gem { background: rgba(164, 208, 7, 0.16); border-color: #a4d007; }
.cell.boom { background: rgba(229, 88, 76, 0.3); border-color: var(--red); }
.cell.shown { opacity: 0.5; }
.wtop { display: grid; grid-template-columns: 1fr 1fr; gap: 14px; }
.wamt { font-size: 46px; color: var(--white); font-weight: 300; line-height: 1.1; margin: 4px 0 2px; }
.switch { display: flex; align-items: flex-start; gap: 10px; cursor: pointer; user-select: none; margin-top: 14px; font-size: 13px; }
.switch input { width: 16px; height: 16px; margin-top: 2px; accent-color: var(--link); }
.switch small { display: block; color: var(--faint); font-size: 11px; }
.streak { color: var(--dim); font-size: 12px; margin: 6px 0 12px; }
.stats { display: grid; grid-template-columns: repeat(4, 1fr); gap: 10px; }
.stats div { background: rgba(0, 0, 0, 0.2); padding: 10px 12px; }
.stats b { display: block; color: var(--white); font-weight: 400; font-size: 18px; }
.stats span { font-size: 11px; color: var(--dim); text-transform: uppercase; letter-spacing: 1px; }
.hrow { display: flex; gap: 12px; padding: 8px 0; border-top: 1px solid var(--panel-line); font-size: 13px; align-items: baseline; }
.hrow .w { flex: 1; min-width: 0; }
.hrow .d { color: var(--faint); font-size: 11px; width: 130px; flex: none; }
.hrow .a { width: 100px; text-align: right; flex: none; }
.hrow .b { width: 100px; text-align: right; flex: none; color: var(--faint); }
.plus { color: #a4d007; }
.minus { color: #e5584c; }
@media (max-width: 760px) { .games, .wtop { grid-template-columns: 1fr; } .stats { grid-template-columns: repeat(2, 1fr); } .hrow .b { display: none; } }
</style>
)LEEMMORE1" R"LEEMMORE2(
<div class="subtabs" id="msubs" style="display:none"><span data-m="buy" data-t="mBuy">Buy</span><span data-m="sell" data-t="mSell">Sell</span><span data-m="listings" data-t="mListings">My listings</span></div>

<div class="page xpage" id="mpage">
  <div class="crumb"><span data-t="store">Store</span> &gt; <span data-t="market">Market</span></div>
  <div class="xhero"><div><h1 data-t="marketTitle">Market</h1><p data-t="marketNote">Sell your Lootline items into your wallet: right away, or at your own price - then a buyer comes along (sooner the closer it is to the market price).</p></div></div>
  <div id="msell">
    <p class="hint" data-t="sellHint">Click items to sell them now (the market price less 15%), or List one at your price (5% fee when it sells).</p>
    <div class="xdone" id="sdone"></div>
    <div class="xgrid" id="sgrid"></div>
    <div style="height:100px"></div>
  </div>
  <div id="mlist" class="box"><h2 data-t="mListings">My listings</h2><div id="lrows"></div></div>
</div>
<div class="cart" id="sbar"><div class="cart-in"><div class="thumbs" id="sthumbs"></div><div class="total"><span id="scount"></span><b id="stotal"></b></div><button class="btn buy" id="ssell" data-t="sellNow">Sell now</button></div></div>

<div class="page xpage" id="gpage">
  <div class="crumb"><span data-t="store">Store</span> &gt; <span data-t="games">Games</span></div>
  <div class="xhero"><div><h1 data-t="gamesTitle">Games</h1><p data-t="gamesNote">Play with your Lootline Wallet's money. Lootline's money only - nothing real is ever bet or won.</p></div></div>
  <div class="games">
    <div class="gamelist" id="glist">
      <div class="g on" data-g="crash"><b data-t="crash">Crash</b><span data-t="crashSub">Cash out before it crashes</span></div>
      <div class="g" data-g="coin"><b data-t="coin">Coinflip</b><span data-t="coinSub">T or CT - wins 1.95x</span></div>
      <div class="g" data-g="mines"><b data-t="mines">Mines</b><span data-t="minesSub">Find the gems, miss the mines</span></div>
    </div>
    <div class="box">
      <div class="betrow"><span class="label" data-t="bet">Bet</span><input id="bet" type="number" min="0" step="0.01">
        <button class="btn cancel mini" id="bhalf">1/2</button><button class="btn cancel mini" id="bdouble">2x</button><button class="btn cancel mini" id="bmax" data-t="max">Max</button>
        <span class="gbal" id="gbal"></span></div>
      <div id="g-crash">
        <div class="stage"><canvas id="ccanvas"></canvas><div class="big" id="cbig"><span id="cmult">1.00x</span><small id="csub" data-t="placeBet">Place a bet</small></div></div>
        <div class="betrow" style="margin-top:12px"><span class="label" data-t="auto">Auto cash out</span><input id="cauto" type="number" min="1.01" step="0.01" placeholder="-">
          <button class="btn buy" id="cgo" style="flex:1" data-t="betBtn">Bet</button></div>
        <div class="hist" id="chist"></div>
      </div>
      <div id="g-coin" style="display:none">
        <div class="coinwrap"><div class="coin" id="coin"><div class="ft">T</div><div class="fct">CT</div></div></div>
        <div class="sides"><span class="side on" data-s="0">T</span><span class="side" data-s="1">CT</span></div>
        <div class="actions" style="justify-content:center"><button class="btn buy" id="flip" style="flex:none;min-width:220px" data-t="flip">Flip</button></div>
        <p class="gres" id="coinres"></p>
      </div>
      <div id="g-mines" style="display:none">
        <div class="betrow"><span class="label" data-t="mines">Mines</span><select id="mcount"></select>
          <button class="btn buy" id="mgo" style="flex:1" data-t="start">Start</button><button class="btn cancel" id="mcash" disabled data-t="cashOut">Cash out</button></div>
        <div class="mgrid" id="mgrid"></div>
        <p class="gres" id="mres"></p>
      </div>
      <p class="gres" id="gmsg"></p>
    </div>
  </div>
</div>

<div class="page xpage" id="wpage">
  <div class="crumb"><span data-t="store">Store</span> &gt; <span data-t="wallet">Lootline Wallet</span></div>
  <h1 data-t="wallet">Lootline Wallet</h1>
  <div class="wtop">
    <div class="box"><h2 data-t="balance">Balance</h2><div class="wamt" id="wamt"></div>
      <label class="switch"><input type="checkbox" id="wmode"><span><span data-t="walletOn">Cases, keys and Leem cost money</span><small data-t="walletOnNote">Off: everything is free, like before. The games always use the balance.</small></span></label></div>
    <div class="box"><h2 data-t="bonusTitle">Daily bonus</h2><div class="streak" id="wstreak"></div><button class="btn buy" id="wbonus" style="width:100%"></button>
      <p class="hint" style="margin:12px 0 0" data-t="bonusNote">$5 a day, a dollar more each day in a row (up to $15). Miss a day and it starts again.</p></div>
  </div>
  <div class="box"><h2 data-t="statsTitle">Games</h2><div class="stats" id="wstats"></div></div>
  <div class="box"><h2 data-t="historyTitle">History</h2><div id="whist"></div></div>
</div>
)LEEMMORE2" R"LEEMMORE3(<script>
/* ── the wallet, the Market ── */
const LIST = { owner: "" };   // whose list the server holds now: "x" Explore / Market -> Buy, "s" Market -> Sell
const W = { on: true, balance: 0, rate: 1, currency: "USD", bonus: {}, stats: {}, history: [] };
const S = { batch: 0, items: [], sel: new Set(), busy: false, asked: 0, listing: -1 };
const M = { sub: "buy", timer: 0 };
const PAGES = ["mpage", "gpage", "wpage"];

const wm = usd => money((usd || 0) * (W.rate || 1));
const toCents = local => Math.round((local || 0) / (W.rate || 1) * 100);

function navOn(id) { ["goStore", "goExplore", "goMarket", "goGames"].forEach(n => $(n).classList.toggle("on", n === id)); }

function hideExtra() {
  PAGES.forEach(id => $(id).style.display = "none");
  $("sbar").classList.remove("show");
  if (M.timer) { clearInterval(M.timer); M.timer = 0; }
}

function hideAll() {
  if (window.__closeTimer) { clearInterval(window.__closeTimer); window.__closeTimer = 0; $("closing").textContent = ""; }
  hideExtra();
  document.querySelector(".page:not(.xpage)").style.display = "none";
  $("xpage").style.display = "none"; $("cart").classList.remove("show");
}

async function wallet(action) {
  try { setWallet(await (await fetch(base + "/wallet" + (action ? "/" + action : ""), { method: action ? "POST" : "GET", cache: "no-store" })).json()); } catch (e) { }
}

function setWallet(w) {
  if (!w || w.balance === undefined) return;
  Object.assign(W, w);
  if (W.currency) X.cur = W.currency;
  $("wbal").textContent = W.on ? wm(W.balance) : t("free", "Free");
  const note = $("payNote");
  note.textContent = W.on ? t("walletPay", "Paid from your Lootline Wallet - balance %s. Lootline's money only: nothing real is charged.").replace("%s", wm(W.balance))
                          : t("walletNote", "Free - nothing is charged and nothing leaves this PC.");
  gbal();
  if ($("wpage").style.display === "block") renderWallet();
}

function subsOn() { $("msubs").querySelectorAll("span").forEach(s => s.classList.toggle("on", s.dataset.m === M.sub)); }

// Explore's page as Market -> Buy (other words, no category chips, the Market's tabs on top) or as the Store (every case
// and key; store = true)
function marketMode(on, store) {
  X.market = on;
  $("xtitle").textContent = store ? t("store", "Store") : on ? t("marketTitle", "Market") : t("exploreTitle", "Explore more");
  $("xnote").textContent = store ? t("storeNote", "Every case and its key, at the price list's prices. Paid from your Lootline Wallet.")
    : on ? t("marketBuyNote", "Other players' listings - some under the market price, some over. Bought from your Lootline Wallet.") : X.note0;
  $("xcrumb").textContent = store ? t("casesKeys", "Cases & keys") : on ? t("market", "Market") : t("explore", "Explore");
  $("chips").style.display = on || store ? "none" : "";
  $("shuffle").style.display = store ? "none" : "";
  $("shuffle").querySelector("span").textContent = on ? t("refresh", "Refresh") : t("shuffle", "Shuffle");
  if (on) { $("xpage").insertBefore($("msubs"), $("chips")); $("msubs").style.display = "flex"; subsOn(); }
  else if ($("msubs").parentNode === $("xpage")) $("msubs").style.display = "none";
}

function showMarket(sub) {
  if (X.busy || S.busy) return;
  M.sub = sub || M.sub || "buy";
  hideAll(); navOn("goMarket");
  if (M.sub === "buy") {
    marketMode(true);
    $("xpage").style.display = "block";
    if (X.cat !== "market" || LIST.owner !== "x") load("market");
    cart();
  } else {
    marketMode(false);
    $("mpage").style.display = "block";
    $("mpage").insertBefore($("msubs"), $("msell")); $("msubs").style.display = "flex"; subsOn();
    $("msell").style.display = M.sub === "sell" ? "block" : "none";
    $("mlist").style.display = M.sub === "listings" ? "block" : "none";
    if (M.sub === "sell") loadSell();
    else { listings(); M.timer = setInterval(listings, 3000); }
  }
  window.scrollTo(0, 0);
}

async function loadSell() {
  LIST.owner = "s"; S.sel.clear(); S.listing = -1; sbar();
  $("sdone").style.display = "none";
  $("sgrid").innerHTML = '<div class="skel"></div>'.repeat(10);
  const asked = ++S.asked;
  let batch = 0;
  try { const r = await (await fetch(base + "/explore/mine", { method: "POST" })).json(); batch = r.batch || 0; } catch (e) { }
  for (let i = 0; batch && i < 120; ++i) {
    await sleep(200);
    if (asked !== S.asked) return;
    let s = null;
    try { s = await (await fetch(base + "/explore-state", { cache: "no-store" })).json(); } catch (e) { continue; }
    if (s.batch !== batch) return;
    if (s.ready) { S.batch = batch; S.items = s.items || []; X.cur = s.currency || X.cur; sgrid(); return; }
  }
  if (asked === S.asked) $("sgrid").innerHTML = '<div class="empty">' + esc(t("noAnswer", "Lootline didn't answer - is CS2 still running?")) + '</div>';
}

function scard(it, i) {
  const off = it.listed || it.gone, sel = S.sel.has(i);
  const tag = it.gone ? t("soldTag", "Sold") : it.listed ? t("listedTag", "Listed") : "";
  return '<div class="card' + (sel ? " sel" : "") + (off ? " owned" : "") + (S.listing === i ? " listing" : "") + '" data-i="' + i + '" style="animation-delay:' + Math.min(i * 18, 400) + 'ms">' +
    (tag ? '<div class="tag">' + esc(tag) + '</div>' : "") +
    '<div class="badge">&#10003;</div><div class="pic" style="--rarity:' + esc(it.rarity || "#4b5a69") + '"><img src="' + xsrc(S.batch, i) + '" alt="" onerror="xretry(this)"></div>' +
    '<div class="info"><div class="n">' + esc(it.name) + '</div><div class="s">' + esc(it.sub || "") + '</div>' +
    '<div class="row"><span class="p">' + esc(it.price || "") + '</span><span class="add">' + esc(t("getNow", "Now %s").replace("%s", wm(it.usd * 0.85))) + '</span></div>' +
    (off ? "" : '<div class="acts"><button class="btn cancel mini" data-list="' + i + '">' + esc(t("listBtn", "List...")) + '</button></div>' +
      '<div class="listbox"><input type="number" min="0.03" step="0.01" id="lp' + i + '" value="' + (it.value || 0).toFixed(2) + '"><button class="btn buy mini" data-go="' + i + '">' + esc(t("listGo", "List")) + '</button></div>') +
    '</div></div>';
}

function sgrid() {
  if (!S.items.length) { $("sgrid").innerHTML = '<div class="empty">' + esc(t("noSell", "None of your Lootline items has a price yet - open some cases first.")) + '</div>'; sbar(); return; }
  $("sgrid").innerHTML = S.items.map((it, i) => scard(it, i)).join("");
  $("sgrid").querySelectorAll(".card").forEach(el => el.addEventListener("click", e => {
    const i = +el.dataset.i, it = S.items[i];
    if (e.target.closest("[data-list]")) return openSell(i);   // the Sell window (leem_page_item.h)
    if (e.target.closest("[data-go]")) return listItem(i);
    if (e.target.closest(".listbox") || it.listed || it.gone || S.busy) return;
    if (S.sel.has(i)) S.sel.delete(i); else S.sel.add(i);
    el.classList.toggle("sel", S.sel.has(i)); sbar();
  }));
  sbar();
}

function sbar() {
  const picks = [...S.sel];
  $("sbar").classList.toggle("show", picks.length > 0 && $("mpage").style.display === "block" && M.sub === "sell");
  $("sthumbs").innerHTML = picks.slice(-12).map(i => '<div class="pic" style="--rarity:' + esc(S.items[i].rarity || "#4b5a69") + '"><img src="' + xsrc(S.batch, i) + '" alt="" onerror="xretry(this)"></div>').join("");
  $("scount").textContent = t("youGet", "You get");
  $("stotal").textContent = wm(picks.reduce((sum, i) => sum + (S.items[i].usd || 0) * 0.85, 0));
  $("ssell").disabled = S.busy || !picks.length;
  $("ssell").textContent = S.busy ? t("selling", "Selling...") : t("sellN", "Sell now (%s)").replace("%s", picks.length);
}

function sdone(text, fail) { const el = $("sdone"); el.className = "xdone" + (fail ? " fail" : ""); el.textContent = text; el.style.display = "flex"; }

async function sellNow() {
  const picks = [...S.sel];
  if (!picks.length || S.busy) return;
  S.busy = true; sbar();
  let r = null;
  try { r = await (await fetch(base + "/xsell/" + picks.map(i => S.batch + ":" + i).join(","), { method: "POST" })).json(); } catch (e) { }
  S.busy = false;
  if (r && r.ok) {
    setWallet(r);
    picks.forEach(i => S.items[i].gone = true);
    S.sel.clear(); sgrid();
    sdone(t("soldN", "Sold %s for %s - it's in your wallet.").replace("%s", r.sold).replace("%s", wm(r.paid)));
  } else { sbar(); sdone(t("sellFail", "Nothing was sold - those items may be gone already."), true); }
}

async function listItem(i) {
  const local = parseFloat($("lp" + i).value);
  if (!(local > 0)) return;
  let r = null;
  try { r = await (await fetch(base + "/xlist/" + S.batch + "/" + i + "/" + toCents(local), { method: "POST" })).json(); } catch (e) { }
  if (r && r.ok) { S.items[i].listed = true; S.listing = -1; S.sel.delete(i); sgrid(); sdone(t("listedOk", "Listed. Buyers come in My listings.")); }
  else sdone(t("listFail", "It couldn't be listed (listed already, or too many listings)."), true);
}

function chanceText(ratio) {
  return ratio <= 1.0 ? t("fast", "a buyer usually comes within a minute or two") : ratio <= 1.1 ? t("mid", "a few minutes, usually")
       : ratio <= 1.25 ? t("slow", "it may take a while") : t("slower", "a long wait - lower it, or wait for an offer");
}

async function listings() {
  let r = null;
  try { r = await (await fetch(base + "/listings", { cache: "no-store" })).json(); } catch (e) { return; }
  setWallet(r.wallet);
  const rows = r.listings || [];
  if (!rows.length) { $("lrows").innerHTML = '<div class="empty">' + esc(t("noListings", "Nothing listed yet - Market -> Sell -> List.")) + '</div>'; return; }
  $("lrows").innerHTML = rows.map(l => {
    const ratio = l.market > 0 ? l.ask / l.market : 1;
    const state = l.state === "sold" ? '<div class="st sold">' + esc(t("soldTo", "Sold to %s - you got %s").replace("%s", l.buyer).replace("%s", wm(l.paid))) + '</div>'
      : l.state === "cancelled" ? '<div class="st">' + esc(t("cancelledL", "Taken off the market")) + '</div>'
      : l.state === "gone" ? '<div class="st">' + esc(t("goneL", "Not in your inventory any more")) + '</div>'
      : '<div class="st">' + esc(t("waiting", "Waiting for a buyer - %s").replace("%s", chanceText(ratio))) + '</div>';
    const offer = l.state === "listed" && l.offer > 0 ? '<div class="offer"><span>' + esc(t("offers", "%s offers %s").replace("%s", l.offerBy).replace("%s", wm(l.offer))) + '</span>' +
      '<button class="btn buy mini" data-a="accept" data-id="' + l.id + '">' + esc(t("accept", "Accept")) + '</button><button class="btn cancel mini" data-a="decline" data-id="' + l.id + '">' + esc(t("decline", "Decline")) + '</button></div>' : "";
    const cancel = l.state === "listed" ? '<button class="btn cancel mini" data-a="cancel" data-id="' + l.id + '">' + esc(t("unlist", "Take off")) + '</button>' : "";
    return '<div class="lrow" style="--rarity:' + esc(l.rarity || "#4b5a69") + '"><div class="what"><div class="name">' + esc(l.name) + '</div>' +
      '<div class="meta">' + esc(t("asking", "Asking %s - market %s").replace("%s", wm(l.ask)).replace("%s", wm(l.market))) + '</div>' + state + offer + '</div>' + cancel + '</div>';
  }).join("");
  $("lrows").querySelectorAll("[data-a]").forEach(b => b.addEventListener("click", async () => {
    b.disabled = true;
    try { await fetch(base + "/listing/" + b.dataset.id + "/" + b.dataset.a, { method: "POST" }); } catch (e) { }
    listings();
  }));
}
)LEEMMORE3" R"LEEMMORE4(
// the Store tab without a CS2 order: every case and key, into the cart like Explore's
function showShop() {
  if (X.busy || S.busy) return;
  hideAll(); navOn("goStore");
  marketMode(false, true);
  $("xpage").style.display = "block";
  if (X.cat !== "store" || LIST.owner !== "x") load("store");
  cart();
  window.scrollTo(0, 0);
}

/* ── the wallet's page ── */
function showWallet() {
  if (X.busy || S.busy) return;
  hideAll(); navOn("");
  $("wpage").style.display = "block";
  renderWallet(); wallet();
  window.scrollTo(0, 0);
}

function renderWallet() {
  $("wamt").textContent = wm(W.balance);
  $("wmode").checked = !!W.on;
  const b = W.bonus || {};
  $("wstreak").textContent = t("streakN", "Days in a row: %s").replace("%s", b.streak || 0);
  $("wbonus").disabled = !b.ready;
  $("wbonus").textContent = b.ready ? t("claim", "Claim %s").replace("%s", wm(b.amount)) : t("tomorrow", "Taken today - come back tomorrow");
  const s = W.stats || {};
  $("wstats").innerHTML = [[s.games || 0, t("played", "Played")], [wm(s.wagered), t("wagered", "Bet")], [wm(s.won), t("won", "Won")], [wm(s.best), t("best", "Best win")]]
    .map(x => '<div><b>' + esc(x[0]) + '</b><span>' + esc(x[1]) + '</span></div>').join("");
  const lang = ORDER && ORDER.lang === "ru" ? "ru-RU" : "en-US";
  $("whist").innerHTML = (W.history || []).length ? W.history.map(h => '<div class="hrow"><span class="d">' + esc(new Date(h.at * 1000).toLocaleString(lang, { dateStyle: "short", timeStyle: "short" })) + '</span>' +
    '<span class="w">' + esc(h.what) + '</span><span class="a ' + (h.amount >= 0 ? "plus" : "minus") + '">' + (h.amount >= 0 ? "+" : "-") + esc(wm(Math.abs(h.amount))) + '</span>' +
    '<span class="b">' + esc(wm(h.balance)) + '</span></div>').join("") : '<div class="empty">' + esc(t("noHistory", "Nothing yet.")) + '</div>';
}

/* ── the games ── */
const G = { game: "crash", betSet: false };
const C = { running: false, round: 0, crash: 0, bet: 0, start: 0, cashed: false, paid: 0, hist: [] };
const CN = { side: 0, busy: false, turn: 0 };
const MN = { round: 0, open: false, bet: 0, busy: false };
const GEM = '<svg viewBox="0 0 24 24"><path d="M6 3h12l4 6-10 12L2 9z" fill="#a4d007"/><path d="M2 9h20M9 3l3 6 3-6M12 9v12" stroke="#5f7a04" stroke-width="1.2" fill="none"/></svg>';
const MINE = '<svg viewBox="0 0 24 24"><circle cx="12" cy="13" r="7" fill="#e5584c"/><path d="M12 2v4M12 20v2M3 13h2M19 13h2M5.6 6.6l1.8 1.8M16.6 17.6l1.8 1.8M5.6 19.4l1.8-1.8M16.6 8.4l1.8-1.8" stroke="#e5584c" stroke-width="2" stroke-linecap="round"/><circle cx="9.5" cy="10.5" r="2" fill="#fff" opacity=".6"/></svg>';

function showGames() {
  if (X.busy || S.busy) return;
  hideAll(); navOn("goGames");
  $("gpage").style.display = "block";
  if (!G.betSet) { $("bet").value = Math.max(0.1, Math.floor((W.balance || 0) * (W.rate || 1) * 0.05 * 100) / 100).toFixed(2); G.betSet = true; }
  pickGame(G.game); gbal(); crashDraw(0, 1, "idle");
  window.scrollTo(0, 0);
}

function pickGame(g) {
  if (C.running || MN.open || CN.busy) return;
  G.game = g; gmsg("");
  $("glist").querySelectorAll(".g").forEach(el => el.classList.toggle("on", el.dataset.g === g));
  ["crash", "coin", "mines"].forEach(n => $("g-" + n).style.display = n === g ? "block" : "none");
}

function gbal() { if ($("gbal")) $("gbal").innerHTML = esc(t("balance", "Balance")) + ': <b>' + esc(wm(W.balance)) + '</b>'; }
function gmsg(text, cls) { $("gmsg").className = "gres" + (cls ? " " + cls : ""); $("gmsg").textContent = text || ""; }

function betCents() {
  const local = parseFloat($("bet").value);
  if (!(local > 0)) { gmsg(t("betFirst", "Type a bet first."), "lose"); return 0; }
  const cents = toCents(local);
  if (cents < 1) { gmsg(t("betSmall", "That bet is too small."), "lose"); return 0; }
  if (cents / 100 > W.balance + 1e-9) { gmsg(t("noMoney", "Not enough in your wallet - Wallet -> Daily bonus, or sell something on the Market."), "lose"); return 0; }
  gmsg(""); return cents;
}

async function game(path) {
  let r = null;
  try { r = await (await fetch(base + "/game/" + path, { method: "POST" })).json(); } catch (e) { r = { ok: false, error: t("noAnswer", "Lootline didn't answer - is CS2 still running?") }; }
  if (r && r.balance !== undefined) { W.balance = r.balance; $("wbal").textContent = W.on ? wm(W.balance) : t("free", "Free"); gbal(); }
  return r || { ok: false };
}

function crashDraw(sec, mult, mode) {
  const cv = $("ccanvas"), dpr = window.devicePixelRatio || 1, w = cv.clientWidth, h = cv.clientHeight;
  if (!w || !h) return;
  if (cv.width !== Math.round(w * dpr)) { cv.width = Math.round(w * dpr); cv.height = Math.round(h * dpr); }
  const g = cv.getContext("2d");
  g.setTransform(dpr, 0, 0, dpr, 0, 0); g.clearRect(0, 0, w, h);
  g.strokeStyle = "rgba(255,255,255,0.05)"; g.lineWidth = 1;
  for (let i = 1; i < 5; ++i) { g.beginPath(); g.moveTo(0, h * i / 5); g.lineTo(w, h * i / 5); g.stroke(); }
  if (mode === "idle") return;
  const tMax = Math.max(6, sec * 1.15), mMax = Math.max(2, 1 + (mult - 1) * 1.2);
  const X0 = s => 12 + (w - 24) * s / tMax, Y0 = m => h - 14 - (h - 40) * (m - 1) / (mMax - 1);
  const colour = mode === "crashed" ? "#e5584c" : mode === "won" ? "#a4d007" : "#66c0f4";
  g.beginPath(); g.moveTo(X0(0), Y0(1));
  for (let i = 1; i <= 60; ++i) { const s = sec * i / 60; g.lineTo(X0(s), Y0(Math.min(mult, Math.exp(0.09 * s)))); }
  const grad = g.createLinearGradient(0, 0, 0, h);
  grad.addColorStop(0, colour + "55"); grad.addColorStop(1, colour + "00");
  g.lineTo(X0(sec), h); g.lineTo(X0(0), h); g.closePath(); g.fillStyle = grad; g.fill();
  g.beginPath(); g.moveTo(X0(0), Y0(1));
  for (let i = 1; i <= 60; ++i) { const s = sec * i / 60; g.lineTo(X0(s), Y0(Math.min(mult, Math.exp(0.09 * s)))); }
  g.strokeStyle = colour; g.lineWidth = 3; g.lineJoin = "round"; g.stroke();
  g.beginPath(); g.arc(X0(sec), Y0(mult), 5, 0, Math.PI * 2); g.fillStyle = colour; g.fill();
}
)LEEMMORE4" R"LEEMMORE5(
async function crashGo() {
  if (C.running) { if (!C.cashed) crashCash(); return; }
  const cents = betCents();
  if (!cents) return;
  $("cgo").disabled = true;
  const r = await game("crash/start/" + cents);
  $("cgo").disabled = false;
  if (!r.ok) return gmsg(r.error || "", "lose");
  Object.assign(C, { running: true, round: r.round, crash: r.crash, bet: cents / 100, start: performance.now(), cashed: false, cashedAt: 0, paid: 0 });
  $("cbig").className = "big"; $("csub").textContent = t("rising", "Cash out before it crashes");
  requestAnimationFrame(crashFrame);
}

function crashFrame(now) {
  if (!C.running) return;
  const sec = (now - C.start) / 1000;
  let mult = Math.floor(Math.exp(0.09 * sec) * 100) / 100;
  const auto = parseFloat($("cauto").value);
  if (!C.cashed && auto >= 1.01 && mult >= auto && auto <= C.crash) crashCash(auto);
  // cashed out: the round ends a moment later (a high crash point could take a minute to rise to)
  if (mult >= C.crash || (C.cashed && C.cashedAt && now - C.cashedAt > 1200)) { mult = C.crash; return crashEnd(sec); }
  $("cmult").textContent = mult.toFixed(2) + "x";
  crashDraw(sec, mult, C.cashed ? "won" : "run");
  $("cgo").textContent = C.cashed ? t("cashedN", "Cashed out %s").replace("%s", wm(C.paid)) : t("cashOutN", "Cash out %s").replace("%s", wm(C.bet * mult));
  $("cgo").disabled = C.cashed;
  requestAnimationFrame(crashFrame);
}

async function crashCash(at) {
  if (C.cashed || !C.running) return;
  C.cashed = true;
  const mult = at || Math.floor(Math.exp(0.09 * (performance.now() - C.start) / 1000) * 100) / 100;
  const r = await game("crash/cash/" + C.round + "/" + Math.floor(mult * 100));
  if (r.ok && r.win) { C.paid = r.paid; C.cashedAt = performance.now(); $("cbig").className = "big won"; $("csub").textContent = t("youWon", "You won %s").replace("%s", wm(r.paid)); gmsg(t("cashedAt", "Cashed out at %sx").replace("%s", mult.toFixed(2)), "win"); }
}

function crashEnd(sec) {
  C.running = false;
  $("cmult").textContent = C.crash.toFixed(2) + "x";
  crashDraw(sec, C.crash, C.cashed ? "won" : "crashed");
  if (!C.cashed) { $("cbig").className = "big crashed"; $("csub").textContent = t("crashedAt", "Crashed"); gmsg(t("lostN", "Lost %s").replace("%s", wm(C.bet)), "lose"); }
  C.hist.unshift(C.crash); C.hist = C.hist.slice(0, 12);
  $("chist").innerHTML = C.hist.map(v => '<span class="' + (v < 2 ? "lo" : "hi") + '">' + v.toFixed(2) + 'x</span>').join("");
  $("cgo").disabled = false; $("cgo").textContent = t("betBtn", "Bet");
}

async function flip() {
  if (CN.busy) return;
  const cents = betCents();
  if (!cents) return;
  CN.busy = true; $("flip").disabled = true; $("coinres").textContent = ""; $("coinres").className = "gres";
  const r = await game("coinflip/flip/" + cents + "/" + CN.side);
  if (!r.ok) { CN.busy = false; $("flip").disabled = false; return gmsg(r.error || "", "lose"); }
  CN.turn += 1800 + ((CN.turn / 180 + r.result) % 2 ? 180 : 0);
  $("coin").style.transform = "rotateY(" + CN.turn + "deg)";
  await sleep(1550);
  const win = r.win;
  $("coinres").className = "gres " + (win ? "win" : "lose");
  $("coinres").textContent = (r.result ? "CT" : "T") + " - " + (win ? t("youWon", "You won %s").replace("%s", wm(r.paid)) : t("lostN", "Lost %s").replace("%s", wm(cents / 100)));
  CN.busy = false; $("flip").disabled = false;
}

function minesBoard(enabled) {
  $("mgrid").innerHTML = Array.from({ length: 25 }, (_, i) => '<div class="cell' + (enabled ? "" : " off") + '" data-c="' + i + '"></div>').join("");
  $("mgrid").querySelectorAll(".cell").forEach(el => el.addEventListener("click", () => minesOpen(+el.dataset.c, el)));
}

function minesReveal(mines, hit) {
  (mines || []).forEach(i => { const el = $("mgrid").querySelector('[data-c="' + i + '"]'); if (el && i !== hit) { el.classList.add("open", "shown"); el.innerHTML = MINE; } });
  $("mgrid").querySelectorAll(".cell:not(.open)").forEach(el => el.classList.add("off"));
}

async function minesGo() {
  if (MN.open || MN.busy) return;
  const cents = betCents();
  if (!cents) return;
  MN.busy = true;
  const r = await game("mines/start/" + cents + "/" + $("mcount").value);
  MN.busy = false;
  if (!r.ok) return gmsg(r.error || "", "lose");
  Object.assign(MN, { round: r.round, open: true, bet: cents / 100 });
  minesBoard(true);
  $("mgo").disabled = true; $("mcash").disabled = false; $("mcash").textContent = t("cashOutN", "Cash out %s").replace("%s", wm(MN.bet));
  $("mres").className = "gres"; $("mres").textContent = t("nextX", "Next gem: %sx").replace("%s", (r.next || 1).toFixed(2));
}

async function minesOpen(i, el) {
  if (!MN.open || MN.busy || el.classList.contains("open")) return;
  MN.busy = true;
  const r = await game("mines/open/" + MN.round + "/" + i);
  MN.busy = false;
  if (!r.ok) return gmsg(r.error || "", "lose");
  el.classList.add("open");
  if (r.mine) {
    el.classList.add("boom"); el.innerHTML = MINE; minesReveal(r.mines, i); minesEnd();
    $("mres").className = "gres lose"; $("mres").textContent = t("boomLost", "Boom - lost %s").replace("%s", wm(MN.bet));
    return;
  }
  el.classList.add("gem"); el.innerHTML = GEM;
  if (r.done) { minesReveal(r.mines); minesEnd(); $("mres").className = "gres win"; $("mres").textContent = t("youWon", "You won %s").replace("%s", wm(r.paid)); return; }
  $("mcash").textContent = t("cashOutN", "Cash out %s").replace("%s", wm(MN.bet * r.multiplier));
  $("mres").className = "gres"; $("mres").textContent = r.multiplier.toFixed(2) + "x - " + t("nextX", "Next gem: %sx").replace("%s", (r.next || r.multiplier).toFixed(2));
}

async function minesCash() {
  if (!MN.open || MN.busy) return;
  MN.busy = true;
  const r = await game("mines/cash/" + MN.round);
  MN.busy = false;
  if (!r.ok) return gmsg(r.error || "", "lose");
  minesReveal(r.mines); minesEnd();
  $("mres").className = "gres win"; $("mres").textContent = t("youWon", "You won %s").replace("%s", wm(r.paid)) + " (" + r.multiplier.toFixed(2) + "x)";
}

function minesEnd() { MN.open = false; $("mgo").disabled = false; $("mcash").disabled = true; $("mcash").textContent = t("cashOut", "Cash out"); }
)LEEMMORE5" R"LEEMMORE6(
Object.assign(RU, {
  storeNote: "Все кейсы и ключи к ним по ценам из списка. Оплата из кошелька Lootline.", casesKeys: "Кейсы и ключи",
  market: "Маркет", games: "Игры", mBuy: "Купить", mSell: "Продать", mListings: "Мои лоты", marketTitle: "Маркет",
  marketNote: "Продавайте свои предметы Lootline в кошелёк: сразу или по своей цене - тогда придёт покупатель (тем скорее, чем ближе цена к рыночной).",
  marketBuyNote: "Лоты других игроков - какие-то дешевле рынка, какие-то дороже. Оплата из кошелька Lootline.", refresh: "Обновить",
  sellHint: "Нажмите на предметы, чтобы продать сразу (рыночная цена минус 15%), или выставьте один по своей цене (5% комиссии при продаже).",
  sellNow: "Продать сразу", getNow: "Сразу %s", listBtn: "Выставить...", listGo: "Выставить", soldTag: "Продано", listedTag: "Выставлено",
  noSell: "У ваших предметов Lootline пока нет цены - сначала откройте кейсы.", youGet: "Вы получите", selling: "Продажа...", sellN: "Продать сразу (%s)",
  soldN: "Продано: %s за %s - деньги в кошельке.", sellFail: "Ничего не продано - возможно, этих предметов уже нет.",
  listedOk: "Выставлено. Покупатели - во вкладке «Мои лоты».", listFail: "Не удалось выставить (уже выставлено или слишком много лотов).",
  fast: "покупатель обычно находится за минуту-две", mid: "обычно несколько минут", slow: "может занять время", slower: "долго - снизьте цену или ждите предложения",
  noListings: "Пока ничего не выставлено - Маркет -> Продать -> Выставить.", soldTo: "Продано игроку %s - вы получили %s", cancelledL: "Снято с продажи",
  goneL: "Этого предмета больше нет в инвентаре", waiting: "Ждём покупателя - %s", offers: "%s предлагает %s", accept: "Принять", decline: "Отклонить",
  unlist: "Снять", asking: "Цена %s - рынок %s", gamesTitle: "Игры", gamesNote: "Играйте на деньги кошелька Lootline. Только деньги Lootline - ничего настоящего не ставится и не выигрывается.",
  crash: "Краш", crashSub: "Заберите до того, как упадёт", coin: "Монетка", coinSub: "T или CT - выигрыш 1.95x", mines: "Мины", minesSub: "Ищите самоцветы, обходите мины",
  bet: "Ставка", max: "Макс", placeBet: "Сделайте ставку", auto: "Автовывод", betBtn: "Ставка", flip: "Подбросить", start: "Начать", cashOut: "Забрать",
  balance: "Баланс", walletOn: "Кейсы, ключи и Leem стоят денег", walletOnNote: "Выключено: всё бесплатно, как раньше. Игры всегда на баланс.",
  bonusTitle: "Ежедневный бонус", bonusNote: "$5 в день, на доллар больше за каждый день подряд (до $15). Пропустили день - всё сначала.",
  statsTitle: "Игры", historyTitle: "История", walletPay: "Оплата из кошелька Lootline - баланс %s. Только деньги Lootline: ничего настоящего не списывается.",
  streakN: "Дней подряд: %s", claim: "Забрать %s", tomorrow: "Уже получено - приходите завтра", played: "Сыграно", wagered: "Поставлено", won: "Выиграно",
  best: "Лучший выигрыш", noHistory: "Пока ничего.", betFirst: "Сначала введите ставку.", betSmall: "Слишком маленькая ставка.",
  noMoney: "Не хватает денег - Кошелёк -> Ежедневный бонус, или продайте что-нибудь на Маркете.", rising: "Заберите, пока не упало",
  cashedN: "Забрано %s", cashOutN: "Забрать %s", youWon: "Выигрыш %s", cashedAt: "Забрано на %sx", crashedAt: "Упало", lostN: "Проигрыш %s",
  nextX: "Следующий самоцвет: %sx", boomLost: "Бум - проигрыш %s"
});

// the new pages go above the footer
const foot = document.querySelector(".foot");
[$("msubs"), $("mpage"), $("sbar"), $("gpage"), $("wpage")].forEach(el => document.body.insertBefore(el, foot));
for (let i = 1; i <= 24; ++i) $("mcount").insertAdjacentHTML("beforeend", '<option value="' + i + '"' + (i === 3 ? " selected" : "") + '>' + i + '</option>');
minesBoard(false);

$("goMarket").addEventListener("click", () => showMarket());
$("goGames").addEventListener("click", showGames);
$("goWallet").addEventListener("click", showWallet);
$("msubs").querySelectorAll("span").forEach(s => s.addEventListener("click", () => showMarket(s.dataset.m)));
$("ssell").addEventListener("click", sellNow);
$("glist").querySelectorAll(".g").forEach(el => el.addEventListener("click", () => pickGame(el.dataset.g)));
$("bhalf").addEventListener("click", () => { $("bet").value = Math.max(0.01, (parseFloat($("bet").value) || 0) / 2).toFixed(2); });
$("bdouble").addEventListener("click", () => { $("bet").value = Math.min(W.balance * W.rate, (parseFloat($("bet").value) || 0) * 2).toFixed(2); });
$("bmax").addEventListener("click", () => { $("bet").value = (Math.floor(W.balance * W.rate * 100) / 100).toFixed(2); });
$("cgo").addEventListener("click", crashGo);
$("flip").addEventListener("click", flip);
document.querySelectorAll(".side").forEach(s => s.addEventListener("click", () => { if (CN.busy) return; CN.side = +s.dataset.s; document.querySelectorAll(".side").forEach(x => x.classList.toggle("on", x === s)); }));
$("mgo").addEventListener("click", minesGo);
$("mcash").addEventListener("click", minesCash);
$("wbonus").addEventListener("click", () => wallet("bonus"));
$("wmode").addEventListener("change", e => wallet("mode/" + (e.target.checked ? "on" : "off")));
window.addEventListener("resize", () => { if (!C.running && G.game === "crash") crashDraw(0, 1, "idle"); });

translate();
X.note0 = $("xnote").textContent;
render();
show("review");
wallet();
// opened from Lootline's menu (no order): straight to Explore
if (!ORDER || !ORDER.lines.length) showExplore();
</script>
)LEEMMORE6";
