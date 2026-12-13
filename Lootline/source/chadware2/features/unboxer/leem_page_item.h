#pragma once

// Leem Market, as close to a community market as Leem gets (in Leem's own look): the market home (your active listings /
// buy orders / market history, the search with advanced options, the popular items table with pages, market activity),
// the item page (its picture and description, wear tabs, Leem's own price history, sell / buy order books, the listings
// with stickers and charms, Buy Now, buy orders, recent activity) and the Sell window (buyer pays / you receive). Put in
// after LEEM_PAGE_MORE. Several raw strings: MSVC takes at most ~16 KB in one.
inline constexpr const char* LEEM_PAGE_ITEM = R"LEEMITEM1(<style>
.xgrid .card .add { border: 1px solid rgba(102, 192, 244, 0.45); padding: 4px 8px; border-radius: 2px; cursor: pointer; transition: background .15s, color .15s; }
.xgrid .card .add:hover { background: rgba(102, 192, 244, 0.22); color: var(--white); }
.xgrid .card.sel .add { border-color: #a4d007; }
.xgrid .card.owned .add { border-color: transparent; cursor: default; }
.back { cursor: pointer; color: var(--link); }
.back:hover { color: var(--white); }
.mtop { display: flex; justify-content: space-between; align-items: flex-end; gap: 16px; flex-wrap: wrap; margin-bottom: 14px; }
.mtop h1 { margin: 4px 0; }
.mtop p { margin: 0; color: var(--dim); font-size: 13px; }
.wbox { background: var(--panel); padding: 10px 16px; text-align: right; font-size: 12px; color: var(--dim); }
.wbox b { display: block; color: #a4d007; font-size: 20px; font-weight: 400; }
.wbox span { color: var(--link); cursor: pointer; }
.mtabs { display: flex; border-bottom: 1px solid var(--panel-line); margin-bottom: 4px; }
.mtabs span { padding: 9px 16px; cursor: pointer; color: var(--dim); font-size: 13px; border-bottom: 2px solid transparent; margin-bottom: -1px; }
.mtabs span.on { color: var(--white); border-bottom-color: var(--link); }
.mlayout { display: grid; grid-template-columns: minmax(0, 1fr) 270px; gap: 18px; align-items: start; }
.sbar2 { display: flex; gap: 8px; }
.sbar2 .btn { flex: none; width: auto; min-width: 110px; }
.sbar2 input { flex: 1; min-width: 0; height: 34px; background: rgba(0, 0, 0, 0.35); border: 1px solid var(--panel-line); color: var(--white); padding: 0 10px; font: inherit; font-size: 14px; }
.adv { display: none; grid-template-columns: repeat(5, 1fr); gap: 8px; margin-top: 10px; }
.adv.show { display: grid; }
.adv label { font-size: 11px; color: var(--dim); text-transform: uppercase; letter-spacing: 1px; display: block; margin-bottom: 4px; }
.adv select, .filters2 input, .filters2 select, .oform input { height: 30px; width: 100%; background: rgba(0, 0, 0, 0.35); border: 1px solid var(--panel-line); color: var(--white); padding: 0 8px; font: inherit; font-size: 13px; border-radius: 2px; }
.advt { color: var(--link); font-size: 12px; cursor: pointer; margin-top: 8px; display: inline-block; }
.thead, .trow { display: grid; grid-template-columns: 70px minmax(0, 1fr) 110px 130px; gap: 12px; align-items: center; }
.thead { color: var(--faint); font-size: 11px; text-transform: uppercase; letter-spacing: 1px; padding: 14px 10px 6px; }
.trow { padding: 8px 10px; background: rgba(0, 0, 0, 0.2); margin-bottom: 4px; cursor: pointer; border-left: 3px solid var(--rarity, #4b5a69); transition: background .15s; }
.trow:hover { background: rgba(102, 192, 244, 0.1); }
.trow .tpic { height: 50px; display: flex; align-items: center; justify-content: center; }
.trow .tpic img { max-width: 66px; max-height: 50px; }
.trow .tn { color: var(--rarity, var(--white)); font-size: 14px; }
.trow .tg { color: var(--faint); font-size: 11px; margin-top: 3px; }
.trow .tq { color: var(--text); text-align: right; }
.trow .tp { text-align: right; color: var(--faint); font-size: 11px; }
.trow .tp b { display: block; color: #acdbf5; font-size: 15px; font-weight: 400; }
.pager { display: flex; justify-content: space-between; align-items: center; gap: 10px; margin-top: 10px; color: var(--dim); font-size: 12px; flex-wrap: wrap; }
.pages { display: flex; gap: 3px; flex-wrap: wrap; }
.pages span { min-width: 26px; height: 26px; padding: 0 6px; display: inline-flex; align-items: center; justify-content: center; cursor: pointer; background: rgba(0, 0, 0, 0.3); color: var(--text); }
.pages span.on { background: var(--link); color: #1b2838; }
.pages span.off { cursor: default; opacity: 0.4; }
.pages i { padding: 0 4px; font-style: normal; color: var(--faint); }
.feed .fe { padding: 8px 0; border-top: 1px solid var(--panel-line); font-size: 12px; color: var(--dim); }
.feed .fe b { color: var(--white); font-weight: 400; }
.feed .fe .w { color: var(--faint); font-size: 11px; display: block; margin-top: 2px; }
.ilayout { display: grid; grid-template-columns: 330px minmax(0, 1fr); gap: 18px; align-items: start; }
.idesc .ibig { height: 220px; display: flex; align-items: center; justify-content: center; background: radial-gradient(ellipse at 50% 60%, rgba(255, 255, 255, 0.07), transparent 70%); border-bottom: 3px solid var(--rarity, #4b5a69); }
.idesc .ibig img { max-width: 300px; max-height: 210px; }
.idesc h2 { margin: 12px 0 2px; color: var(--rarity, var(--white)); font-size: 18px; text-transform: none; letter-spacing: 0; }
.idesc .game { color: var(--faint); font-size: 12px; }
.idesc .tl { color: var(--rarity, var(--text)); font-size: 13px; margin-top: 8px; }
.idesc .ext { color: var(--text); font-size: 13px; margin-top: 4px; }
.idesc .dsc { color: var(--dim); font-size: 12px; margin-top: 10px; line-height: 1.5; white-space: pre-line; }
.idesc .coll { margin-top: 12px; font-size: 12px; }
.idesc .coll b { color: var(--white); font-weight: 400; display: block; margin-bottom: 4px; }
.idesc .coll div { padding: 1px 0; }
.idesc .coll .me { font-weight: 700; }
.wtabs { display: flex; gap: 2px; flex-wrap: wrap; }
.wtab { background: var(--panel); padding: 8px 12px 7px; text-align: center; cursor: pointer; border-top: 2px solid transparent; min-width: 100px; }
.wtab.on { border-top-color: var(--link); background: rgba(102, 192, 244, 0.14); }
.wtab b { display: block; color: var(--white); font-weight: 400; font-size: 12px; margin-bottom: 2px; }
.wtab .p1 { color: #acdbf5; font-size: 13px; display: block; }
.wtab .p2 { color: #cf6a32; font-size: 11px; display: block; min-height: 14px; }
.wtab .p2.sv { color: #ffd700; }
.vtog { display: flex; gap: 14px; align-items: center; padding: 0 6px; }
.tog { display: flex; align-items: center; gap: 6px; cursor: pointer; font-size: 13px; user-select: none; }
.tog.st { color: #cf6a32; } .tog.sv { color: #ffd700; } .tog.off { opacity: 0.35; cursor: default; }
.chead { display: flex; justify-content: space-between; align-items: center; gap: 10px; flex-wrap: wrap; }
.ranges { display: flex; }
.ranges span { padding: 5px 13px; cursor: pointer; color: var(--dim); font-size: 12px; background: rgba(0, 0, 0, 0.25); }
.ranges span.on { color: var(--white); background: rgba(102, 192, 244, 0.25); }
.chartbox { position: relative; margin-top: 10px; background: rgba(0, 0, 0, 0.22); }
.chartbox canvas { width: 100%; height: 260px; display: block; }
.tip { position: absolute; pointer-events: none; background: rgba(23, 26, 33, 0.96); border: 1px solid var(--panel-line); padding: 6px 9px; font-size: 12px; display: none; white-space: nowrap; color: var(--white); z-index: 2; }
.tip span { display: block; color: var(--dim); }
.books { display: grid; grid-template-columns: 1fr 1fr; gap: 14px; }
.book .sum { font-size: 13px; color: var(--dim); margin-bottom: 8px; min-height: 36px; }
.book .sum b { color: var(--white); font-weight: 400; }
.book table { width: 100%; border-collapse: collapse; font-size: 12px; margin-top: 8px; }
.book th { text-align: left; color: var(--faint); font-weight: 400; padding: 4px 6px; border-bottom: 1px solid var(--panel-line); }
.book td { padding: 4px 6px; color: var(--text); }
.book td:last-child, .book th:last-child { text-align: right; }
.oform { display: none; gap: 8px; align-items: center; flex-wrap: wrap; margin-top: 10px; }
.oform.show { display: flex; }
.oform input { width: 100px; }
.omsg { width: 100%; font-size: 12px; color: var(--dim); }
.omsg.bad { color: var(--red); }
.ostate { font-size: 12px; margin-top: 4px; color: var(--dim); }
.ostate.done { color: #a4d007; }
.filters2 { display: grid; grid-template-columns: 2fr 1fr 1fr 1fr 1fr 1.4fr; gap: 6px; margin-bottom: 10px; }
.lrow2 { display: grid; grid-template-columns: 80px minmax(0, 1fr) 130px 120px; gap: 12px; align-items: center; padding: 10px; background: rgba(0, 0, 0, 0.2); margin-bottom: 4px; border-left: 3px solid var(--rarity, #4b5a69); }
.lrow2.owned { opacity: 0.45; }
.lrow2 .lp { height: 56px; display: flex; align-items: center; justify-content: center; }
.lrow2 .lp img { max-width: 76px; max-height: 56px; }
.lrow2 .ln { color: var(--rarity, var(--white)); font-size: 13px; }
.lrow2 .ls { color: var(--faint); font-size: 11px; margin-top: 3px; }
.lrow2 .fbar { height: 4px; position: relative; margin-top: 6px; max-width: 260px; background: linear-gradient(90deg, #3b9b3b 0 7%, #7cbc4a 7% 15%, #c9c33f 15% 38%, #d98a32 38% 45%, #c7493a 45% 100%); }
.lrow2 .fbar i { position: absolute; top: -3px; width: 2px; height: 10px; margin-left: -1px; background: #fff; box-shadow: 0 0 3px #000; }
.stks { display: flex; gap: 3px; margin-top: 6px; align-items: center; }
.stks img { width: 34px; height: 26px; object-fit: contain; background: rgba(0, 0, 0, 0.25); }
.stks .chm img { width: 30px; height: 26px; }
.lrow2 .lpr { text-align: right; }
.lrow2 .lpr b { display: block; color: #acdbf5; font-size: 15px; font-weight: 400; }
.lrow2 .lpr small { color: var(--faint); font-size: 11px; }
.lrow2 .lb { text-align: right; }
.lrow2 .lb .btn { width: 100%; }
.lrow2 .lc { display: block; font-size: 11px; color: var(--link); cursor: pointer; margin-top: 5px; }
.lrow2 .lc.in { color: #a4d007; }
.modal { position: fixed; inset: 0; z-index: 20; background: rgba(0, 0, 0, 0.72); display: none; align-items: center; justify-content: center; padding: 16px; }
.modal.show { display: flex; }
.mbox { background: #1b2838; border: 1px solid var(--panel-line); box-shadow: 0 20px 60px rgba(0, 0, 0, 0.6); width: 560px; max-width: 100%; padding: 22px 24px; }
.mbox h2 { margin-top: 0; }
.mitem { display: flex; gap: 14px; align-items: center; background: rgba(0, 0, 0, 0.25); padding: 10px; border-left: 3px solid var(--rarity, #4b5a69); }
.mitem .mp { width: 96px; height: 70px; display: flex; align-items: center; justify-content: center; flex: none; }
.mitem .mp img { max-width: 92px; max-height: 68px; }
.mitem .mn { color: var(--rarity, var(--white)); }
.mitem .ms { color: var(--faint); font-size: 12px; margin-top: 3px; }
.mrow { display: flex; justify-content: space-between; padding: 7px 0; font-size: 13px; border-bottom: 1px solid var(--panel-line); }
.mrow b { color: var(--white); font-weight: 400; }
.mrow input { width: 120px; height: 30px; background: rgba(0, 0, 0, 0.35); border: 1px solid var(--panel-line); color: var(--white); padding: 0 8px; font: inherit; text-align: right; }
.mmsg { font-size: 13px; margin-top: 10px; min-height: 18px; color: var(--dim); }
.mmsg.bad { color: var(--red); } .mmsg.good { color: #a4d007; }
@media (max-width: 860px) { .mlayout, .ilayout, .books { grid-template-columns: 1fr; } .adv { grid-template-columns: repeat(2, 1fr); } .filters2 { grid-template-columns: 1fr 1fr; } .lrow2 { grid-template-columns: 60px minmax(0, 1fr) 100px; } .lrow2 .lb { grid-column: 2 / -1; } .thead, .trow { grid-template-columns: 54px minmax(0, 1fr) 90px; } .trow .tq, .thead .tq { display: none; } }
</style>
)LEEMITEM1" R"LEEMITEM2(
<div class="page xpage" id="fpage">
  <div class="crumb"><span data-t="store">Store</span> &gt; <span data-t="market">Market</span></div>
  <div class="mtop"><div><h1 data-t="lcm">Leem Community Market</h1><p data-t="lcmNote">Buy and sell items with other Leem traders for Lootline Wallet funds.</p></div>
    <div class="wbox"><span data-t="walletBal">Wallet balance</span><b id="fbal"></b><span id="finv" data-t="viewInv">View inventory</span></div></div>
  <div class="box"><div class="mtabs" id="mytabs"><span data-y="sell" class="on"></span><span data-y="buy"></span><span data-y="hist" data-t="mHistory">Market history</span></div><div id="myrows"></div></div>
  <div class="mlayout">
    <div class="box">
      <div class="sbar2"><input id="fq2" data-ph="searchMarket" placeholder="Search the market"><button class="btn buy mini" id="fgo" style="height:34px" data-t="search">Search</button></div>
      <span class="advt" id="fadvt" data-t="advanced">Show advanced options...</span>
      <div class="adv" id="fadv">
        <div><label data-t="typeL">Type</label><select id="ftype"></select></div>
        <div><label data-t="qualityL">Quality</label><select id="fqual"></select></div>
        <div><label data-t="rarityL">Rarity</label><select id="frar"></select></div>
        <div><label data-t="exteriorL">Exterior</label><select id="fext"></select></div>
        <div><label data-t="sortL">Sort by</label><select id="fsort2"></select></div>
      </div>
      <div class="thead"><span></span><span data-t="nameH">Name</span><span class="tq" style="text-align:right" data-t="qtyH">Quantity</span><span style="text-align:right" data-t="priceH">Price</span></div>
      <div id="frows"></div>
      <div class="pager"><span id="fshow"></span><div class="pages" id="fpages"></div></div>
    </div>
    <div class="box feed"><h2 data-t="activity">Market activity</h2><div id="ffeed"></div></div>
  </div>
</div>

<div class="page xpage" id="ipage">
  <div class="crumb"><span class="back" id="iback">&lt; <span data-t="back">Back</span></span> &nbsp;|&nbsp; <span data-t="lcm">Leem Community Market</span> &gt; Counter-Strike 2 &gt; <span id="icrumb"></span></div>
  <div class="ilayout">
    <div class="box idesc" id="idesc"></div>
    <div>
      <div style="display:flex;align-items:stretch;flex-wrap:wrap;gap:8px"><div class="wtabs" id="wtabs"></div>
        <div class="vtog"><label class="tog st" id="tst"><input type="checkbox" id="ist"><span>StatTrak&#8482;</span></label><label class="tog sv" id="tsv"><input type="checkbox" id="isv"><span>Souvenir</span></label></div></div>
      <div class="box" style="margin-top:12px">
        <div class="chead"><h2 style="margin:0" data-t="median">Median sale prices</h2>
          <div class="ranges" id="ranges"><span data-r="7" data-t="week">Week</span><span data-r="30" class="on" data-t="month">Month</span><span data-r="365" data-t="year">Year</span><span data-r="0" data-t="lifetime">Lifetime</span></div></div>
        <div class="chartbox"><canvas id="ichart"></canvas><div class="tip" id="itip"></div></div>
        <p class="hint" style="margin:8px 0 0" data-t="histNote">Leem's own market: sales between Lootline's bot traders, led by the price list's prices. Only on this PC.</p>
      </div>
      <div class="books">
        <div class="box book"><div class="sum" id="sellsum"></div><button class="btn buy mini" id="bjump" data-t="buyDots">Buy...</button><table id="selltab"></table></div>
        <div class="box book"><div class="sum" id="buysum"></div><button class="btn cancel mini" id="oopen" data-t="placeOrder">Place buy order...</button>
          <div class="oform" id="oform"><input id="oeach" type="number" min="0.03" step="0.01" data-ph="each"><input id="oqty" type="number" min="1" max="20" step="1" value="1" style="width:60px"><span id="ototal"></span><button class="btn buy mini" id="oplace" data-t="place">Place order</button><div class="omsg" id="omsg"></div></div>
          <table id="buytab"></table><div id="orows"></div></div>
      </div>
    </div>
  </div>
  <div class="box" id="ilist"><h2 data-t="listingsH">Listings</h2>
    <div class="filters2"><input id="fq" data-ph="searchL"><input id="fpmin" type="number" min="0" step="0.01" data-ph="minPh"><input id="fpmax" type="number" min="0" step="0.01" data-ph="maxPh"><input id="ffmin" type="number" min="0" max="1" step="0.001" placeholder="float 0.00"><input id="ffmax" type="number" min="0" max="1" step="0.001" placeholder="float 1.00">
      <select id="fsort"><option value="pa" data-t="sPa">Price (low to high)</option><option value="pd" data-t="sPd">Price (high to low)</option><option value="fa" data-t="sFa">Float (low to high)</option><option value="fd" data-t="sFd">Float (high to low)</option><option value="st" data-t="sSt">Stickers first</option></select></div>
    <div id="lrows2"></div>
    <div class="pager"><span id="lshow"></span><div class="pages" id="lpages"></div></div>
  </div>
  <div class="box feed"><h2 data-t="recent">Recent activity</h2><div id="ifeed"></div></div>
  <div style="height:90px"></div>
</div>

<div class="modal" id="bnow"><div class="mbox"><h2 data-t="buyItem">Buy item</h2><div class="mitem" id="bitem"></div>
  <div class="mrow"><span data-t="priceH">Price</span><b id="bprice"></b></div>
  <div class="mrow"><span data-t="walletBal">Wallet balance</span><b id="bbal"></b></div>
  <label class="agree" id="bagreeL"><input type="checkbox" id="bagree"><span data-t="agree">I agree to the terms of the Leem Subscriber Agreement.</span></label>
  <div class="mmsg" id="bmsg"></div>
  <div class="actions"><button class="btn buy" id="bgo" data-t="purchase">Purchase</button><button class="btn cancel" id="bclose" data-t="cancel">Cancel</button></div></div></div>

<div class="modal" id="sellbox"><div class="mbox"><h2 data-t="sellItem">Put an item up for sale</h2><div class="mitem" id="sitem"></div>
  <div class="mrow"><span data-t="startingL">Starting at</span><b id="sstart"></b></div>
  <div class="mrow"><span data-t="youReceive">You receive</span><input id="srecv" type="number" min="0.03" step="0.01"></div>
  <div class="mrow"><span data-t="buyerPays">Buyer pays</span><input id="spays" type="number" min="0.03" step="0.01"></div>
  <p class="hint" style="margin:8px 0 0" data-t="feeNote">The buyer pays 15% on top of what you receive (Leem 5% + Lootline 10%), like a community market.</p>
  <label class="agree"><input type="checkbox" id="sagree"><span data-t="agree">I agree to the terms of the Leem Subscriber Agreement.</span></label>
  <div class="mmsg" id="smsg"></div>
  <div class="actions"><button class="btn buy" id="sgo" data-t="putUp">OK, put it up for sale</button><button class="btn cancel" id="sclose" data-t="cancel">Cancel</button></div></div></div>
)LEEMITEM2" R"LEEMITEM3(<script>
/* ── Leem Market: shared bits ── */
const F = { batch: 0, items: [], info: null, page: 0, asked: 0 };
const I = { batch: 0, items: [], info: null, tab: 0, st: false, sv: false, range: 30, asked: 0, series: [], shown: [], page: 0, back: "x" };
const FEE = 1.15;
const PER = 10;

function hash32(s) { let h = 2166136261; for (const c of s) { h ^= c.codePointAt(0); h = Math.imul(h, 16777619); } return h >>> 0; }
function rng(seed) { let a = seed >>> 0; return () => { a = (a + 0x6D2B79F5) >>> 0; let x = Math.imul(a ^ (a >>> 15), 1 | a); x = (x + Math.imul(x ^ (x >>> 7), 61 | x)) ^ x; return ((x ^ (x >>> 14)) >>> 0) / 4294967296; }; }
function gauss(r) { let u = 0; while (!u) u = r(); return Math.sqrt(-2 * Math.log(u)) * Math.cos(2 * Math.PI * r()); }
const DAY = 86400000, EPOCH_DAY = Math.floor(Date.UTC(2023, 9, 1) / DAY);
const NAMES = ["eco_round", "pistol_pete_", "flashbang99", "molly_mike", "AWPaholic", "ct_spawn", "b_site_bob", "nova_nine", "smokecriminal", "deagle_dan", "rush_b_ronny", "tec9_tina", "half_buy", "one_tap_tom", "lurker_lou", "entry_eric", "clutch_or_kick", "spray_n_pray"];
const pickName = r => NAMES[Math.floor(r() * NAMES.length) % NAMES.length];
const fmtInt = n => (n || 0).toLocaleString(ORDER && ORDER.lang === "ru" ? "ru-RU" : "en-US");

// every character but letters and digits as %XX (the server takes nothing else in a search)
function enc(s) { return Array.from(new TextEncoder().encode(s)).map(b => (b >= 48 && b <= 57) || (b >= 65 && b <= 90) || (b >= 97 && b <= 122) ? String.fromCharCode(b) : "%" + b.toString(16).toUpperCase().padStart(2, "0")).join(""); }

// a list from the server: ask for it, wait until it's made
async function fetchList(category, asked, isCurrent) {
  let batch = 0;
  try { const r = await (await fetch(base + "/explore/" + category, { method: "POST" })).json(); batch = r.batch || 0; } catch (e) { }
  for (let n = 0; batch && n < 150; ++n) {
    await sleep(200);
    if (!isCurrent(asked)) return null;
    let s = null;
    try { s = await (await fetch(base + "/explore-state", { cache: "no-store" })).json(); } catch (e) { continue; }
    if (s.batch !== batch) return null;
    if (s.ready) return Object.assign(s, { batch: batch });
  }
  return isCurrent(asked) ? { failed: true } : null;
}

// page numbers like a market's: < 1 ... 4 5 6 ... 40 >
function pager(el, page, pages, go) {
  const nums = new Set([0, pages - 1, page - 2, page - 1, page, page + 1, page + 2].filter(p => p >= 0 && p < pages));
  let html = '<span class="' + (page > 0 ? "" : "off") + '" data-p="' + (page - 1) + '">&lt;</span>', last = -1;
  [...nums].sort((a, b) => a - b).forEach(p => { if (p - last > 1) html += "<i>...</i>"; html += '<span class="' + (p === page ? "on" : "") + '" data-p="' + p + '">' + (p + 1) + '</span>'; last = p; });
  html += '<span class="' + (page < pages - 1 ? "" : "off") + '" data-p="' + (page + 1) + '">&gt;</span>';
  el.innerHTML = pages > 1 ? html : "";
  el.querySelectorAll("span").forEach(s => s.addEventListener("click", () => { const p = +s.dataset.p; if (!s.classList.contains("off") && p !== page && p >= 0 && p < pages) go(p); }));
}

function ago(sec) {
  return sec < 60 ? t("secAgo", "%s seconds ago").replace("%s", Math.max(1, Math.round(sec))) : sec < 3600 ? t("minAgo", "%s minutes ago").replace("%s", Math.round(sec / 60))
    : t("hourAgo", "%s hours ago").replace("%s", Math.round(sec / 3600));
}

// Leem's history of one item / wear / variant: a walk from the epoch to today (the same every time - the seed is its
// name), mean-reverting around today's price; its last 14 days bend onto today's price, so older days never change
function history(key, price) {
  if (!(price > 0)) return [];
  const r = rng(hash32(key)), today = Math.floor(Date.now() / DAY), n = Math.max(2, today - EPOCH_DAY + 1), lp = Math.log(price);
  const xs = new Array(n);
  let x = lp + (r() - 0.5) * 0.7, drift = 0;
  for (let i = 0; i < n; ++i) {
    drift = drift * 0.96 + gauss(r) * 0.003;
    x += 0.025 * (lp - x) + drift + gauss(r) * 0.028;
    if (r() < 0.003) x += 0.05 + r() * 0.12;
    xs[i] = x;
  }
  const end = xs[n - 1], bend = Math.min(14, n);
  for (let k = 0; k < bend; ++k) xs[n - bend + k] += (lp - end) * Math.pow((k + 1) / bend, 2);
  const base = Math.max(1, 70 / Math.pow(Math.max(price, 0.05), 0.55));
  return xs.map((v, i) => {
    const day = EPOCH_DAY + i, weekend = [0, 6].includes(new Date(day * DAY).getUTCDay());
    return { t: day * DAY, p: Math.exp(v), v: Math.max(0, Math.round(base * (0.45 + r() * 1.1) * (weekend ? 1.3 : 1))) };
  });
}

function intraday(days, key) {
  const out = [];
  days.forEach((d, i) => {
    const next = days[i + 1] || d, r = rng(hash32(key + "@" + d.t));
    for (let k = 0; k < 6; ++k) out.push({ t: d.t + k * DAY / 6, p: (d.p + (next.p - d.p) * k / 6) * (1 + gauss(r) * 0.012), v: Math.round(d.v / 6 * (0.5 + r())) });
  });
  return out;
}

const variant = () => I.st ? "st" : I.sv ? "sv" : "n";
const WEARKEY = { "Factory New": "w0", "Minimal Wear": "w1", "Field-Tested": "w2", "Well-Worn": "w3", "Battle-Scarred": "w4" };
const wearName = tb => t(WEARKEY[tb.name] || "", tb.name);
const imoney = usd => money((usd || 0) * ((I.info && I.info.rate) || W.rate || 1));
function tabOf(i) { return (I.info && I.info.tabs && I.info.tabs[i]) || null; }
function curUsd() { const tb = tabOf(I.tab); return tb ? (tb[variant() + "Usd"] || 0) : (I.info ? I.info.nUsd || 0 : 0); }
function hasTabs() { return !!(I.info && I.info.tabs && I.info.tabs.length); }

function drawChart(hoverX) {
  const cv = $("ichart"), dpr = window.devicePixelRatio || 1, w = cv.clientWidth, h = cv.clientHeight;
  if (!w || !h) return;
  if (cv.width !== Math.round(w * dpr)) { cv.width = Math.round(w * dpr); cv.height = Math.round(h * dpr); }
  const g = cv.getContext("2d");
  g.setTransform(dpr, 0, 0, dpr, 0, 0); g.clearRect(0, 0, w, h);
  let pts = I.range ? I.series.slice(-(I.range + 1)) : I.series;
  if (I.range === 7) pts = intraday(pts, (I.info ? I.info.name : "") + variant() + I.tab);
  I.shown = pts;
  g.font = "11px Arial"; g.fillStyle = "#8f98a0";
  if (pts.length < 2) { g.fillText(t("noSales", "No sales yet"), w / 2 - 30, h / 2); return; }
  const L = 64, R = 40, T = 12, B = 26, pw = w - L - R, ph = h - T - B;
  let lo = Infinity, hi = 0, vmax = 1;
  pts.forEach(p => { lo = Math.min(lo, p.p); hi = Math.max(hi, p.p); vmax = Math.max(vmax, p.v); });
  const pad = (hi - lo) * 0.12 || hi * 0.1; lo = Math.max(0, lo - pad); hi += pad;
  const X0 = i => L + pw * i / (pts.length - 1), Y0 = p => T + ph - ph * (p - lo) / (hi - lo), V0 = v => T + ph - ph * 0.45 * v / vmax;
  g.strokeStyle = "rgba(255,255,255,0.06)"; g.lineWidth = 1;
  for (let k = 0; k <= 4; ++k) {
    const y = T + ph * k / 4; g.beginPath(); g.moveTo(L, y); g.lineTo(L + pw, y); g.stroke();
    g.fillStyle = "#8f98a0"; g.textAlign = "right"; g.fillText(imoney(hi - (hi - lo) * k / 4), L - 6, y + 4);
    const vol = vmax * (1 - k / 4) / 0.45;
    g.textAlign = "left"; g.fillStyle = "#4b8fc4";
    if (vol <= vmax * 1.01) g.fillText(String(Math.round(vol)), L + pw + 6, y + 4);
  }
  const bw = Math.max(1, pw / pts.length * 0.7);
  g.fillStyle = "rgba(75, 143, 196, 0.45)";
  pts.forEach((p, i) => { const y = V0(p.v); g.fillRect(X0(i) - bw / 2, y, bw, T + ph - y); });
  g.beginPath(); pts.forEach((p, i) => i ? g.lineTo(X0(i), Y0(p.p)) : g.moveTo(X0(i), Y0(p.p)));
  g.strokeStyle = "#a4d007"; g.lineWidth = 1.6; g.lineJoin = "round"; g.stroke();
  const lang = ORDER && ORDER.lang === "ru" ? "ru-RU" : "en-US";
  g.fillStyle = "#8f98a0"; g.textAlign = "center";
  for (let k = 0; k <= 4; ++k) {
    const i = Math.round((pts.length - 1) * k / 4), d = new Date(pts[i].t);
    g.fillText(d.toLocaleDateString(lang, I.range === 7 ? { day: "numeric", month: "short", hour: "2-digit" } : I.range && I.range <= 30 ? { day: "numeric", month: "short" } : { month: "short", year: "numeric" }), X0(i), h - 8);
  }
  g.textAlign = "left";
  const tip = $("itip");
  if (hoverX === undefined || hoverX < L || hoverX > L + pw) { tip.style.display = "none"; return; }
  const i = Math.round((hoverX - L) / pw * (pts.length - 1)), p = pts[i];
  g.strokeStyle = "rgba(255,255,255,0.35)"; g.beginPath(); g.moveTo(X0(i), T); g.lineTo(X0(i), T + ph); g.stroke();
  g.beginPath(); g.arc(X0(i), Y0(p.p), 4, 0, Math.PI * 2); g.fillStyle = "#a4d007"; g.fill();
  tip.innerHTML = '<b>' + esc(imoney(p.p)) + '</b><span>' + esc(new Date(p.t).toLocaleString(lang, I.range === 7 ? { dateStyle: "medium", timeStyle: "short" } : { dateStyle: "medium" })) + '</span><span>' + esc(t("soldN2", "%s sold").replace("%s", p.v)) + '</span>';
  tip.style.display = "block";
  tip.style.left = Math.min(X0(i) + 12, w - tip.offsetWidth - 4) + "px"; tip.style.top = Math.max(4, Y0(p.p) - 44) + "px";
}
)LEEMITEM3" R"LEEMITEM4(
/* ── the market home ── */
const TYPES = [["0", "tAll", "All"], ["1", "tRifle", "Rifle"], ["2", "tSniper", "Sniper Rifle"], ["3", "tPistol", "Pistol"], ["4", "tSmg", "SMG"], ["5", "tHeavy", "Heavy"], ["6", "tKnife", "Knife"], ["7", "tGloves", "Gloves"], ["8", "tCase", "Container"], ["9", "tKey", "Key"], ["10", "tSticker", "Sticker"], ["11", "tCharm", "Charm"]];
const QUALS = [["", "any", "Any"], ["0", "qNormal", "Normal"], ["1", "qSt", "StatTrak™"], ["2", "qSv", "Souvenir"], ["3", "qStar", "★ (knives, gloves)"]];
const RARS = [["", "any", "Any"], ["1", "r1", "Consumer Grade"], ["2", "r2", "Industrial Grade"], ["3", "r3", "Mil-Spec Grade"], ["4", "r4", "Restricted"], ["5", "r5", "Classified"], ["6", "r6", "Covert"], ["7", "r7", "Contraband"]];
const EXTS = [["", "any", "Any"], ["0", "w0", "Factory New"], ["1", "w1", "Minimal Wear"], ["2", "w2", "Field-Tested"], ["3", "w3", "Well-Worn"], ["4", "w4", "Battle-Scarred"]];
const SORTS = [["0", "sPop", "Popular"], ["1", "sPa", "Price (low to high)"], ["2", "sPd", "Price (high to low)"], ["3", "sName", "Name"]];
const MY = { tab: "sell", listings: [], orders: [] };

function options(id, list) { $(id).innerHTML = list.map(o => '<option value="' + o[0] + '">' + esc(t(o[1], o[2])) + '</option>').join(""); }

function showFind() {
  if (X.busy || S.busy) return;
  hideAll(); navOn("goMarket");
  M.sub = "buy";
  $("fpage").style.display = "block";
  $("fpage").insertBefore($("msubs"), $("fpage").children[1]); $("msubs").style.display = "flex"; subsOn();
  $("fbal").textContent = W.on ? wm(W.balance) : t("free", "Free");
  if (!F.batch || F.stale) findGo(F.page || 0);
  myMarket(); feedTick(true);
  window.scrollTo(0, 0);
}

async function findGo(page) {
  F.stale = false;
  const cat = "find:" + page + ":" + $("ftype").value + ":" + $("fqual").value + ":" + $("frar").value + ":" + $("fext").value + ":" + $("fsort2").value + ":" + enc($("fq2").value.trim());
  $("frows").innerHTML = '<div class="skel" style="height:66px;margin-bottom:4px"></div>'.repeat(6);
  const asked = ++F.asked;
  const s = await fetchList(cat, asked, a => a === F.asked);
  if (!s) return;
  if (s.failed) { $("frows").innerHTML = '<div class="empty">' + esc(t("noAnswer", "Lootline didn't answer - is CS2 still running?")) + '</div>'; return; }
  Object.assign(F, { batch: s.batch, items: s.items || [], info: s.info || {}, page: (s.info && s.info.page) || 0 });
  X.stale = true;
  findRows();
  if (!FEED.home.length) feedTick(true);
}

function findRows() {
  const info = F.info || {};
  if (!F.items.length) { $("frows").innerHTML = '<div class="empty">' + esc(t("noResults", "No items matched your search.")) + '</div>'; $("fshow").textContent = ""; $("fpages").innerHTML = ""; return; }
  $("frows").innerHTML = F.items.map((it, i) => '<div class="trow" data-i="' + i + '" style="--rarity:' + esc(it.rarity || "#4b5a69") + '"><div class="tpic"><img src="' + xsrc(F.batch, i) + '" alt="" onerror="xretry(this)"></div>' +
    '<div><div class="tn">' + esc(it.name) + '</div><div class="tg">Counter-Strike 2 &middot; ' + esc(t("t_" + it.sub, it.sub || "")) + '</div></div>' +
    '<div class="tq">' + esc(fmtInt(it.qty)) + '</div><div class="tp">' + esc(t("startingL", "Starting at")) + ':<b>' + esc(it.price || "") + '</b></div></div>').join("");
  $("frows").querySelectorAll(".trow").forEach(el => el.addEventListener("click", () => openItem(+el.dataset.i, "f")));
  const from = info.page * (info.per || PER) + 1;
  $("fshow").textContent = t("showing", "Showing %1-%2 of %3 results").replace("%1", fmtInt(from)).replace("%2", fmtInt(from + F.items.length - 1)).replace("%3", fmtInt(info.total));
  pager($("fpages"), info.page || 0, info.pages || 1, p => { findGo(p); window.scrollTo(0, $("fq2").getBoundingClientRect().top + window.scrollY - 80); });
}

// your active listings, buy orders and market history (the wallet's market lines)
async function myMarket() {
  try {
    const [l, o] = await Promise.all([fetch(base + "/listings", { cache: "no-store" }).then(r => r.json()), fetch(base + "/orders", { cache: "no-store" }).then(r => r.json())]);
    MY.listings = l.listings || []; MY.orders = o.orders || [];
    if (o.wallet) setWallet(o.wallet);
  } catch (e) { }
  myRows();
}

function myRows() {
  const live = MY.listings.filter(x => x.state === "listed"), open = MY.orders.filter(x => x.state === "open");
  const tabs = $("mytabs").querySelectorAll("span");
  tabs[0].textContent = t("mySell", "My sell listings (%s)").replace("%s", live.length);
  tabs[1].textContent = t("myBuy", "My buy orders (%s)").replace("%s", open.length);
  tabs.forEach(s => s.classList.toggle("on", s.dataset.y === MY.tab));
  const lang = ORDER && ORDER.lang === "ru" ? "ru-RU" : "en-US", day = sec => new Date(sec * 1000).toLocaleDateString(lang, { day: "numeric", month: "short" });
  let html = "";
  if (MY.tab === "sell") {
    html = live.length ? live.map(x => '<div class="lrow" style="--rarity:' + esc(x.rarity || "#4b5a69") + '"><div class="what"><div class="name">' + esc(x.name) + '</div>' +
      '<div class="meta">' + esc(t("listedOn", "Listed %s").replace("%s", day(x.at))) + ' &middot; ' + esc(wm(x.ask)) + ' (' + esc(t("youGetN", "you receive %s").replace("%s", wm(x.ask / FEE))) + ')</div>' +
      (x.offer > 0 ? '<div class="offer"><span>' + esc(t("offers", "%s offers %s").replace("%s", x.offerBy).replace("%s", wm(x.offer))) + '</span><button class="btn buy mini" data-a="accept" data-id="' + x.id + '">' + esc(t("accept", "Accept")) + '</button><button class="btn cancel mini" data-a="decline" data-id="' + x.id + '">' + esc(t("decline", "Decline")) + '</button></div>' : "") +
      '</div><button class="btn cancel mini" data-a="cancel" data-id="' + x.id + '">' + esc(t("remove", "Remove")) + '</button></div>').join("") : '<div class="empty">' + esc(t("noSellL", "You have no items up for sale. Market -> Sell puts one up.")) + '</div>';
  } else if (MY.tab === "buy") {
    html = open.length ? open.map(x => '<div class="lrow" style="--rarity:' + esc(x.rarity || "#4b5a69") + '"><div class="what"><div class="name">' + esc(x.name) + '</div>' +
      '<div class="meta">' + esc(t("oEach", "%s each - market %s").replace("%s", wm(x.each)).replace("%s", wm(x.market))) + ' &middot; ' + esc(t("oOpen", "Waiting for sellers - %s of %s bought").replace("%s", x.filled).replace("%s", x.qty)) + '</div></div>' +
      '<button class="btn cancel mini" data-o="' + x.id + '">' + esc(t("cancel", "Cancel")) + '</button></div>').join("") : '<div class="empty">' + esc(t("noBuyL", "You have no buy orders. An item's page -> Place buy order.")) + '</div>';
  } else {
    const rows = (W.history || []).filter(h => /Leem|market|Market|[Ss]old|Продан|Маркет|заказ/.test(h.what));
    html = rows.length ? rows.slice(0, 40).map(h => '<div class="hrow"><span class="d">' + esc(new Date(h.at * 1000).toLocaleString(lang, { dateStyle: "short", timeStyle: "short" })) + '</span><span class="w">' + esc(h.what) + '</span>' +
      '<span class="a ' + (h.amount >= 0 ? "plus" : "minus") + '">' + (h.amount > 0 ? "+" : h.amount < 0 ? "-" : "") + esc(wm(Math.abs(h.amount))) + '</span></div>').join("") : '<div class="empty">' + esc(t("noHistory", "Nothing yet.")) + '</div>';
  }
  $("myrows").innerHTML = html;
  $("myrows").querySelectorAll("[data-a]").forEach(b => b.addEventListener("click", async () => { b.disabled = true; try { await fetch(base + "/listing/" + b.dataset.id + "/" + b.dataset.a, { method: "POST" }); } catch (e) { } myMarket(); }));
  $("myrows").querySelectorAll("[data-o]").forEach(b => b.addEventListener("click", async () => { b.disabled = true; try { await fetch(base + "/order/cancel/" + b.dataset.o, { method: "POST" }); } catch (e) { } myMarket(); }));
}

// market activity: listings and sales of what's on the page, coming in now and then
const FEED = { home: [], item: [], timer: 0 };
function feedLine(items, r, forItem) {
  const it = items[Math.floor(r() * items.length) % items.length], usd = (it.usd || 0) * (0.97 + r() * 0.1);
  const a = pickName(r), b = pickName(r), kind = r();
  const what = forItem ? "" : ' <b>' + esc(it.name) + '</b>';
  const text = kind < 0.45 ? t("fBought", "%a purchased%w from %b for %p") : kind < 0.8 ? t("fListed", "%a listed%w for %p") : t("fOrder", "%a placed a buy order for%w at %p");
  return { at: Date.now() / 1000, html: '<b>' + esc(a) + '</b> ' + esc(text).replace("%a", "").replace("%w", what).replace("%b", '<b>' + esc(b) + '</b>').replace("%p", '<b>' + esc(imoney(usd)) + '</b>').trim() };
}
function feedRender() {
  const now = Date.now() / 1000;
  const render = (el, list) => { if (el) el.innerHTML = list.map(f => '<div class="fe">' + f.html + '<span class="w">' + esc(ago(now - f.at)) + '</span></div>').join("") || '<div class="empty">-</div>'; };
  render($("ffeed"), FEED.home); render($("ifeed"), FEED.item);
}
function feedTick(fresh) {
  const r = rng((Date.now() / 1000) | 0);
  const seed = (list, items, forItem) => { if (!items.length) return; if (fresh && !list.length) for (let k = 0; k < 8; ++k) { const f = feedLine(items, r, forItem); f.at -= (8 - k) * (20 + r() * 90); list.unshift(f); } else list.unshift(feedLine(items, r, forItem)); list.length = Math.min(list.length, 12); };
  if ($("fpage").style.display === "block") seed(FEED.home, F.items, false);
  if ($("ipage").style.display === "block") seed(FEED.item, I.items.filter(x => listingOn(x)), true);
  feedRender();
}
)LEEMITEM4" R"LEEMITEM5(
/* ── the item page ── */
function listingOn(it) { return !hasTabs() || (it.tier === I.tab && !!it.st === I.st && !!it.sv === I.sv); }

function descHtml() {
  const info = I.info || {}, tb = tabOf(I.tab);
  let html = '<div class="ibig" style="--rarity:' + esc(info.rarity || "#4b5a69") + '">' + (I.items.length ? '<img src="' + xsrc(I.batch, 0) + '" alt="" onerror="xretry(this)">' : '<span class="none">&#9733;</span>') + '</div>' +
    '<h2 style="--rarity:' + esc(info.rarity || "") + '">' + esc((I.st ? "StatTrak™ " : I.sv ? "Souvenir " : "") + (info.name || "")) + '</h2><div class="game">Counter-Strike 2</div>' +
    '<div class="tl" style="--rarity:' + esc(info.rarity || "") + '">' + esc((I.st ? "StatTrak™ " : I.sv ? "Souvenir " : "") + (info.typeLine || "")) + '</div>';
  if (tb) html += '<div class="ext">' + esc(t("exteriorL", "Exterior")) + ': ' + esc(wearName(tb)) + ' (' + Number(tb.min).toFixed(2) + ' - ' + Number(tb.max).toFixed(2) + ')</div>';
  if (I.st) html += '<div class="dsc" style="color:#cf6a32">' + esc(t("stNote", "This item features StatTrak™ technology, which tracks certain statistics when equipped by its owner.")) + '</div>';
  if (info.description) html += '<div class="dsc">' + esc(String(info.description).replace(/<[^>]*>/g, "")) + '</div>';
  if (info.collection) html += '<div class="coll"><b>' + esc(t("foundIn", "Found in: %s").replace("%s", info.collection)) + '</b>' + (info.collectionItems || []).map(c => '<div class="' + (c.me ? "me" : "") + '" style="color:' + esc(c.colour || "") + '">' + esc(c.name) + '</div>').join("") + '</div>';
  return html;
}

function renderTabs() {
  const tabs = (I.info && I.info.tabs) || [];
  $("wtabs").innerHTML = tabs.map((tb, i) => {
    const main = tb.nPrice || tb.stPrice || tb.svPrice || "-", second = I.sv ? tb.svPrice : tb.stPrice;
    return '<div class="wtab' + (i === I.tab ? " on" : "") + '" data-w="' + i + '"><b>' + esc(wearName(tb)) + '</b><span class="p1">' + esc(main) + '</span><span class="p2' + (I.sv ? " sv" : "") + '">' + esc(second || "") + '</span></div>';
  }).join("");
  $("wtabs").querySelectorAll(".wtab").forEach(el => el.addEventListener("click", () => { I.tab = +el.dataset.w; I.page = 0; itemChanged(); }));
  const anySt = tabs.some(x => x.stUsd > 0), anySv = tabs.some(x => x.svUsd > 0);
  $("tst").classList.toggle("off", !anySt); $("ist").disabled = !anySt; $("ist").checked = I.st;
  $("tsv").classList.toggle("off", !anySv); $("isv").disabled = !anySv; $("isv").checked = I.sv;
  $("tst").style.display = $("tsv").style.display = tabs.length ? "" : "none";
}

function shownListings() {
  const pmin = parseFloat($("fpmin").value), pmax = parseFloat($("fpmax").value), fmin = parseFloat($("ffmin").value), fmax = parseFloat($("ffmax").value), q = $("fq").value.trim().toLowerCase();
  const list = I.items.map((it, i) => [it, i]).filter(([it]) => {
    if (!listingOn(it)) return false;
    const local = (it.usd || 0) * (W.rate || 1);
    if ((pmin > 0 && local < pmin) || (pmax > 0 && local > pmax)) return false;
    if (it.wear >= 0 && ((fmin >= 0 && it.wear < fmin) || (fmax > 0 && it.wear > fmax))) return false;
    return !q || ((it.seller || "") + " " + (it.seed >= 0 ? it.seed : "") + " " + (it.stkn || []).join(" ") + " " + (it.chmn || "")).toLowerCase().includes(q);
  });
  const sort = $("fsort").value;
  const cmp = { pa: (a, b) => a[0].usd - b[0].usd, pd: (a, b) => b[0].usd - a[0].usd, fa: (a, b) => a[0].wear - b[0].wear, fd: (a, b) => b[0].wear - a[0].wear, st: (a, b) => ((b[0].stk || []).length + !!b[0].chm) - ((a[0].stk || []).length + !!a[0].chm) || a[0].usd - b[0].usd }[sort];
  return cmp ? list.sort(cmp) : list;
}

const eimg = key => base + "/eimg/" + I.batch + "/" + key + "?b=" + I.batch;

function listingRow(it, i) {
  const k = I.batch + ":" + i, owned = X.owned.has(k), inCart = X.cart.has(k);
  const stk = (it.stk || []).map((id, n) => '<img src="' + eimg("s" + id) + '" title="' + esc((it.stkn || [])[n] || "") + '" alt="" onerror="xretry(this)">').join("") +
    (it.chm ? '<span class="chm"><img src="' + eimg("c" + it.chm) + '" title="' + esc(it.chmn || "") + '" alt="" onerror="xretry(this)"></span>' : "");
  return '<div class="lrow2' + (owned ? " owned" : "") + '" data-i="' + i + '" style="--rarity:' + esc(it.rarity || "#4b5a69") + '"><div class="lp"><img src="' + xsrc(I.batch, 0) + '" alt="" onerror="xretry(this)"></div>' +
    '<div><div class="ln">' + esc(it.name) + '</div><div class="ls">' + esc([it.sub || "", it.seed >= 0 ? t("pattern", "pattern %s").replace("%s", it.seed) : "", t("seller", "Seller: %s").replace("%s", it.seller || "-")].filter(Boolean).join(" · ")) + '</div>' +
    (it.wear >= 0 ? '<div class="fbar"><i style="left:' + (it.wear * 100).toFixed(2) + '%"></i></div>' : "") + (stk ? '<div class="stks">' + stk + '</div>' : "") + '</div>' +
    '<div class="lpr"><b>' + esc(it.price || "") + '</b><small>' + esc(t("noFee", "%s without fee").replace("%s", imoney((it.usd || 0) / FEE))) + '</small></div>' +
    '<div class="lb">' + (owned ? '<span class="lc in">' + esc(t("owned", "In your inventory")) + '</span>' : '<button class="btn buy mini" data-buy="' + i + '">' + esc(t("buyNowS", "Buy Now")) + '</button><span class="lc' + (inCart ? " in" : "") + '" data-cart="' + i + '">' + esc(inCart ? t("inCart", "In cart") : t("addCart", "Add to cart")) + '</span>') + '</div></div>';
}

function listings() {
  const list = shownListings(), pages = Math.max(1, Math.ceil(list.length / PER));
  I.page = Math.min(I.page, pages - 1);
  const slice = list.slice(I.page * PER, I.page * PER + PER);
  $("lrows2").innerHTML = slice.length ? slice.map(([it, i]) => listingRow(it, i)).join("") : '<div class="empty">' + esc(t("noListingsHere", "No listings here - try another wear, or place a buy order.")) + '</div>';
  $("lrows2").querySelectorAll("[data-buy]").forEach(b => b.addEventListener("click", () => buyNow(+b.dataset.buy)));
  $("lrows2").querySelectorAll("[data-cart]").forEach(b => b.addEventListener("click", () => ipick(+b.dataset.cart)));
  $("lshow").textContent = list.length ? t("showing", "Showing %1-%2 of %3 results").replace("%1", fmtInt(I.page * PER + 1)).replace("%2", fmtInt(I.page * PER + slice.length)).replace("%3", fmtInt(list.length)) : "";
  pager($("lpages"), I.page, pages, p => { I.page = p; listings(); window.scrollTo(0, $("ilist").getBoundingClientRect().top + window.scrollY - 70); });
}

function ipick(i) {
  const k = I.batch + ":" + i;
  if (X.busy || X.owned.has(k)) return;
  if (X.cart.has(k)) X.cart.delete(k); else X.cart.set(k, { b: I.batch, i: i, it: I.items[i], src: xsrc(I.batch, 0) });
  listings(); cart();
}

// the order books: sell orders from the listings, buy requests around them (Leem's bots)
function books() {
  const all = I.items.filter(listingOn).map(x => x.usd).sort((a, b) => a - b);
  const groups = new Map();
  all.forEach(u => { const k = Math.round(u * 100); groups.set(k, (groups.get(k) || 0) + 1); });
  const sells = [...groups.entries()].sort((a, b) => a[0] - b[0]);
  const rows = (list, more) => '<tr><th>' + esc(t("priceH", "Price")) + '</th><th>' + esc(t("qtyH", "Quantity")) + '</th></tr>' + list.map(([c, q]) => '<tr><td>' + esc(imoney(c / 100)) + '</td><td>' + q + '</td></tr>').join("") + more;
  const rest = sells.slice(5).reduce((s, x) => s + x[1], 0);
  $("selltab").innerHTML = sells.length ? rows(sells.slice(0, 5), rest ? '<tr><td>' + esc(t("orMore", "%s or more").replace("%s", imoney(sells[Math.min(5, sells.length - 1)][0] / 100))) + '</td><td>' + rest + '</td></tr>' : "") : "";
  $("sellsum").innerHTML = all.length ? t("forSale", "<b>%n</b> for sale starting at <b>%p</b>").replace("%n", fmtInt(all.length)).replace("%p", esc(imoney(all[0]))) : esc(t("noneListed", "Nobody's selling this one right now"));
  const top = (all[0] || curUsd()) * 0.9, r = rng(hash32((I.info ? I.info.name : "") + I.tab + variant() + Math.floor(Date.now() / 600000)));
  const bids = []; let p = top, total = 0;
  for (let k = 0; k < 6 && p > 0.03; ++k) { const q = 1 + Math.floor(r() * (k ? 40 : 8)); bids.push([Math.round(p * 100), q]); total += q; p *= 0.97 - r() * 0.03; }
  const deeper = Math.round(total * (1.5 + r() * 3));
  $("buytab").innerHTML = bids.length ? rows(bids.slice(0, 5), '<tr><td>' + esc(t("orLess", "%s or less").replace("%s", imoney(bids[bids.length - 1][0] / 100))) + '</td><td>' + (bids[5] ? bids[5][1] : 0) + deeper + '</td></tr>') : "";
  $("buysum").innerHTML = bids.length ? t("toBuy", "<b>%n</b> requests to buy at <b>%p</b> or lower").replace("%n", fmtInt(total + deeper)).replace("%p", esc(imoney(bids[0][0] / 100))) : "";
}

function itemChanged() {
  I.series = history((I.info ? I.info.name : "") + "|" + (tabOf(I.tab) ? tabOf(I.tab).name : "-") + "|" + variant(), curUsd());
  $("idesc").innerHTML = descHtml(); $("idesc").style.setProperty("--rarity", (I.info && I.info.rarity) || "#4b5a69");
  $("icrumb").textContent = (I.st ? "StatTrak™ " : I.sv ? "Souvenir " : "") + ((I.info && I.info.name) || "") + (tabOf(I.tab) ? " (" + tabOf(I.tab).name + ")" : "");
  renderTabs(); drawChart(); listings(); books(); oformUpdate(); orders();
  FEED.item = []; feedTick(true);
}
)LEEMITEM5" R"LEEMITEM6(
async function openItem(i, from) {
  if (X.busy) return;
  const list = from === "f" ? F : { batch: X.batch, items: X.items };
  if (!list.batch) return;
  const src = list.items[i];
  hideExtra(); $("xpage").style.display = "none"; $("fpage").style.display = "none"; $("ipage").style.display = "block"; cart();
  Object.assign(I, { batch: 0, items: [], info: null, tab: 0, st: false, sv: false, series: [], page: 0, back: from === "f" ? "f" : "x" });
  $("icrumb").textContent = src ? src.name : "";
  $("idesc").innerHTML = '<div class="skel" style="height:220px"></div>'; $("wtabs").innerHTML = ""; $("lrows2").innerHTML = '<div class="skel" style="height:76px;margin-bottom:4px"></div>'.repeat(5);
  $("orows").innerHTML = ""; $("oform").classList.remove("show"); $("selltab").innerHTML = $("buytab").innerHTML = $("sellsum").innerHTML = $("buysum").innerHTML = "";
  drawChart(); window.scrollTo(0, 0);
  const asked = ++I.asked;
  const s = await fetchList("item:" + list.batch + ":" + i, asked, a => a === I.asked);
  X.stale = true; F.stale = true;
  if (!s) return;
  if (s.failed) { $("lrows2").innerHTML = '<div class="empty">' + esc(t("noAnswer", "Lootline didn't answer - is CS2 still running?")) + '</div>'; return; }
  Object.assign(I, { batch: s.batch, items: s.items || [], info: s.info || { name: src ? src.name : "", tabs: [] } });
  const tabs = I.info.tabs || [];
  // the clicked one's wear and StatTrak / Souvenir (else the wear with most listings)
  const counts = {}; I.items.forEach(it => { if (it.tier >= 0 && !it.st && !it.sv) counts[it.tier] = (counts[it.tier] || 0) + 1; });
  I.tab = tabs.length ? (+Object.keys(counts).sort((a, b) => counts[b] - counts[a])[0] || 0) : 0;
  const own = src ? tabs.findIndex(tb => (src.name || "").indexOf("(" + tb.name + ")") >= 0 || (src.sub || "").indexOf(tb.name) === 0) : -1;
  if (own >= 0) I.tab = own;
  if (src && /StatTrak/.test(src.name) && tabs.some(x => x.stUsd > 0)) I.st = true;
  else if (src && /^Souvenir /.test(src.name) && tabs.some(x => x.svUsd > 0)) I.sv = true;
  $("oopen").style.display = tabs.length ? "" : "none";
  itemChanged();
}

function itemBack() {
  $("ipage").style.display = "none";
  if (I.back === "f") return showFind();
  $("xpage").style.display = "block"; cart(); window.scrollTo(0, 0);
}

/* Buy Now: one listing, paid from the wallet */
const B = { i: -1, busy: false };
function mitemHtml(it, pic) { return '<div class="mp"><img src="' + pic + '" alt=""></div><div><div class="mn">' + esc(it.name) + '</div><div class="ms">' + esc([it.sub || "", it.seller ? t("seller", "Seller: %s").replace("%s", it.seller) : ""].filter(Boolean).join(" · ")) + '</div></div>'; }
function buyNow(i) {
  const it = I.items[i];
  if (!it || X.busy) return;
  B.i = i;
  $("bitem").style.setProperty("--rarity", it.rarity || "#4b5a69"); $("bitem").innerHTML = mitemHtml(it, xsrc(I.batch, 0));
  $("bprice").textContent = it.price || ""; $("bbal").textContent = W.on ? wm(W.balance) : t("free", "Free");
  $("bagree").checked = false; $("bgo").disabled = true; $("bagreeL").style.display = ""; $("bmsg").className = "mmsg"; $("bmsg").textContent = "";
  $("bgo").textContent = t("purchase", "Purchase"); $("bnow").classList.add("show");
}
async function buyGo() {
  if (B.busy) return;
  if ($("bgo").dataset.done) { $("bnow").classList.remove("show"); delete $("bgo").dataset.done; return post("goto/inventory"); }
  B.busy = true; X.busy = true; $("bgo").disabled = true; $("bmsg").className = "mmsg"; $("bmsg").textContent = t("busyBuy", "Buying...");
  let ok = await post("xbuy/" + I.batch + ":" + B.i), state = null;
  for (let n = 0; ok && n < 100; ++n) { await sleep(300); try { const s = await (await fetch(base + "/explore-state", { cache: "no-store" })).json(); if (s.buy === "done" || s.buy === "failed") { state = s; break; } } catch (e) { } }
  B.busy = false; X.busy = false; wallet();
  if (state && state.buy === "done") {
    X.owned.add(I.batch + ":" + B.i); X.cart.delete(I.batch + ":" + B.i); listings(); cart();
    $("bmsg").className = "mmsg good"; $("bmsg").textContent = t("bought1", "Purchased - it's waiting in CS2's inventory.");
    $("bagreeL").style.display = "none"; $("bgo").disabled = false; $("bgo").dataset.done = "1"; $("bgo").textContent = t("viewInv", "View inventory");
  } else { $("bmsg").className = "mmsg bad"; $("bmsg").textContent = (state && state.message) || t("noAnswer", "Lootline didn't answer - is CS2 still running?"); $("bgo").disabled = !$("bagree").checked; }
}

/* buy orders */
function oformUpdate() {
  const each = parseFloat($("oeach").value) || 0, qty = Math.max(1, Math.min(20, parseInt($("oqty").value) || 1));
  $("ototal").textContent = t("totalN", "Total %s").replace("%s", money(each * qty));
  const usd = curUsd(), ratio = usd > 0 ? (each / (W.rate || 1)) / usd : 0;
  if (!$("omsg").classList.contains("bad"))
    $("omsg").textContent = !(each > 0) ? "" : ratio < 0.7 ? t("oNever", "Under 70% of the market price: no seller will take it.")
      : t("oChance", "A seller comes: %s.").replace("%s", ratio >= 1 ? t("oFast", "usually within a minute") : ratio >= 0.9 ? t("mid", "a few minutes, usually") : t("slow", "it may take a while"));
}
function oformOpen() {
  const show = !$("oform").classList.contains("show");
  $("oform").classList.toggle("show", show);
  if (show) { $("oeach").value = (Math.max(0.03, curUsd() * 0.95) * (W.rate || 1)).toFixed(2); $("oqty").value = 1; $("omsg").className = "omsg"; oformUpdate(); }
}
async function orderPlace() {
  const local = parseFloat($("oeach").value), qty = Math.max(1, Math.min(20, parseInt($("oqty").value) || 1));
  if (!(local > 0)) return;
  $("oplace").disabled = true;
  let r = null;
  try { r = await (await fetch(base + "/order/place/" + I.batch + "/" + I.tab + "/" + (I.st ? 1 : 0) + "/" + (I.sv ? 1 : 0) + "/" + toCents(local) + "/" + qty, { method: "POST" })).json(); } catch (e) { }
  $("oplace").disabled = false;
  if (r && r.wallet) setWallet(r.wallet);
  if (r && r.ok) { $("oform").classList.remove("show"); renderOrders(r.orders); }
  else { $("omsg").className = "omsg bad"; $("omsg").textContent = (r && r.error) || t("noAnswer", "Lootline didn't answer - is CS2 still running?"); setTimeout(() => $("omsg").className = "omsg", 4000); }
}
function renderOrders(list) {
  const info = I.info || {};
  const mine = (list || []).filter(o => o.def === info.def && o.paint === info.paint && o.state === "open");
  $("orows").innerHTML = mine.map(o => '<div class="lrow" style="--rarity:' + esc(o.rarity || "#4b5a69") + '"><div class="what"><div class="name">' + esc(o.name) + '</div>' +
    '<div class="meta">' + esc(t("oEach", "%s each - market %s").replace("%s", wm(o.each)).replace("%s", wm(o.market))) + '</div><div class="ostate">' + esc(t("oOpen", "Waiting for sellers - %s of %s bought").replace("%s", o.filled).replace("%s", o.qty)) + '</div></div>' +
    '<button class="btn cancel mini" data-o="' + o.id + '">' + esc(t("cancel", "Cancel")) + '</button></div>').join("");
  $("orows").querySelectorAll("[data-o]").forEach(b => b.addEventListener("click", async () => { b.disabled = true; let r = null; try { r = await (await fetch(base + "/order/cancel/" + b.dataset.o, { method: "POST" })).json(); } catch (e) { } if (r && r.wallet) setWallet(r.wallet); renderOrders(r ? r.orders : []); }));
}
async function orders() { try { const r = await (await fetch(base + "/orders", { cache: "no-store" })).json(); if (r.wallet) setWallet(r.wallet); renderOrders(r.orders); } catch (e) { } }

/* the Sell window: buyer pays / you receive */
const SL = { i: -1 };
function openSell(i) {
  const it = S.items[i];
  if (!it || it.listed || it.gone) return;
  SL.i = i;
  $("sitem").style.setProperty("--rarity", it.rarity || "#4b5a69"); $("sitem").innerHTML = mitemHtml(it, xsrc(S.batch, i));
  $("sstart").textContent = wm(it.usd);
  $("spays").value = ((it.usd || 0) * (W.rate || 1)).toFixed(2); $("srecv").value = (parseFloat($("spays").value) / FEE).toFixed(2);
  $("sagree").checked = false; $("sgo").disabled = true; $("smsg").className = "mmsg"; $("smsg").textContent = "";
  $("sellbox").classList.add("show");
}
async function sellGo() {
  const pays = parseFloat($("spays").value);
  if (!(pays > 0) || !$("sagree").checked) return;
  $("sgo").disabled = true;
  let r = null;
  try { r = await (await fetch(base + "/xlist/" + S.batch + "/" + SL.i + "/" + toCents(pays), { method: "POST" })).json(); } catch (e) { }
  if (r && r.ok) { S.items[SL.i].listed = true; S.sel.delete(SL.i); sgrid(); $("sellbox").classList.remove("show"); sdone(t("listedOk2", "Listed - it's in My sell listings on the market's front page.")); }
  else { $("smsg").className = "mmsg bad"; $("smsg").textContent = t("listFail", "It couldn't be listed (listed already, or too many listings)."); $("sgo").disabled = false; }
}
)LEEMITEM6" R"LEEMITEM7(
Object.assign(RU, {
  lcm: "Торговая площадка Leem", lcmNote: "Покупайте и продавайте предметы другим трейдерам Leem за деньги кошелька Lootline.", walletBal: "Баланс кошелька",
  viewInv: "Открыть инвентарь", mHistory: "История операций", searchMarket: "Поиск по торговой площадке", search: "Найти", advanced: "Расширенный поиск...",
  typeL: "Тип", qualityL: "Качество", rarityL: "Редкость", exteriorL: "Износ", sortL: "Сортировка", nameH: "Название", qtyH: "Количество", priceH: "Цена",
  activity: "Активность площадки", back: "Назад", median: "Медианные цены продаж", week: "Неделя", month: "Месяц", year: "Год", lifetime: "Всё время",
  histNote: "Собственный рынок Leem: сделки между ботами-торговцами Lootline по ценам из списка. Только на этом ПК.", buyDots: "Купить...", placeOrder: "Заказ на покупку...",
  place: "Разместить", each: "цена за шт.", listingsH: "Лоты", searchL: "продавец, паттерн, наклейка...", minPh: "цена от", maxPh: "цена до",
  sPa: "Цена (по возрастанию)", sPd: "Цена (по убыванию)", sFa: "Float (по возрастанию)", sFd: "Float (по убыванию)", sSt: "Сначала с наклейками", sPop: "Популярные", sName: "Название",
  recent: "Недавняя активность", buyItem: "Покупка предмета", sellItem: "Выставить предмет на продажу", startingL: "Начиная с", youReceive: "Вы получите", buyerPays: "Покупатель платит",
  feeNote: "Покупатель платит на 15% больше, чем получаете вы (Leem 5% + Lootline 10%), как на торговой площадке.", putUp: "Да, выставить на продажу",
  tAll: "Все", tRifle: "Винтовка", tSniper: "Снайперская винтовка", tPistol: "Пистолет", tSmg: "Пистолет-пулемёт", tHeavy: "Тяжёлое", tKnife: "Нож", tGloves: "Перчатки",
  tCase: "Контейнер", tKey: "Ключ", tSticker: "Наклейка", tCharm: "Брелок", any: "Любое", qNormal: "Обычное", qSt: "StatTrak™", qSv: "Сувенир", qStar: "★ (ножи, перчатки)",
  r1: "Ширпотреб", r2: "Промышленное", r3: "Армейское", r4: "Запрещённое", r5: "Засекреченное", r6: "Тайное", r7: "Контрабанда",
  w0: "Прямо с завода", w1: "Немного поношенное", w2: "После полевых испытаний", w3: "Поношенное", w4: "Закалённое в боях",
  noResults: "Ничего не найдено.", showing: "Показано %1-%2 из %3", mySell: "Мои лоты (%s)", myBuy: "Мои заказы (%s)", listedOn: "Выставлено %s", youGetN: "вы получите %s",
  remove: "Снять", noSellL: "У вас нет предметов на продаже. Маркет -> Продать.", noBuyL: "У вас нет заказов. Страница предмета -> Заказ на покупку.",
  fBought: "%a купил%w у %b за %p", fListed: "%a выставил%w за %p", fOrder: "%a разместил заказ на%w по %p", secAgo: "%s с назад", minAgo: "%s мин назад", hourAgo: "%s ч назад",
  exteriorL2: "Износ", stNote: "Этот предмет оснащён технологией StatTrak™, которая отслеживает статистику, когда его использует владелец.", foundIn: "Коллекция: %s",
  pattern: "паттерн %s", seller: "Продавец: %s", noFee: "%s без комиссии", buyNowS: "Купить", noListingsHere: "Здесь нет лотов - выберите другой износ или разместите заказ.",
  orMore: "%s и выше", orLess: "%s и ниже", forSale: "В продаже: <b>%n</b>, начиная с <b>%p</b>", toBuy: "Заказов на покупку: <b>%n</b> по <b>%p</b> и ниже",
  noneListed: "Сейчас это никто не продаёт", noSales: "Продаж пока нет", soldN2: "продано: %s", totalN: "Итого %s", bought1: "Куплено - уже ждёт в инвентаре CS2.",
  oNever: "Ниже 70% рыночной цены: продавец не найдётся.", oChance: "Продавец найдётся: %s.", oFast: "обычно за минуту", oOpen: "Ждём продавцов - куплено %s из %s",
  oEach: "%s за шт. - рынок %s", listedOk2: "Выставлено - лот виден в «Мои лоты» на главной странице площадки.",
  t_Rifle: "Винтовка", "t_Sniper Rifle": "Снайперская винтовка", t_Pistol: "Пистолет", t_SMG: "Пистолет-пулемёт", t_Shotgun: "Дробовик", t_Machinegun: "Пулемёт",
  t_Knife: "Нож", t_Gloves: "Перчатки", t_Container: "Контейнер", t_Key: "Ключ", t_Sticker: "Наклейка", t_Charm: "Брелок", t_Equipment: "Снаряжение"
});

// the pages above the footer; the advanced options' lists; the market's front page is Market -> Buy now
const foot2 = document.querySelector(".foot");
[$("fpage"), $("ipage"), $("bnow"), $("sellbox")].forEach(el => document.body.insertBefore(el, foot2));
PAGES.push("fpage", "ipage");
options("ftype", TYPES); options("fqual", QUALS); options("frar", RARS); options("fext", EXTS); options("fsort2", SORTS);
document.querySelectorAll("[data-ph]").forEach(el => el.placeholder = t(el.dataset.ph, el.placeholder || el.dataset.ph));
$("fq").placeholder = t("searchL", "seller, pattern, sticker..."); $("fpmin").placeholder = t("minPh", "price min"); $("fpmax").placeholder = t("maxPh", "price max"); $("oeach").placeholder = t("each", "price each");
const showMarketOld = showMarket;
showMarket = function (sub) { if ((sub || M.sub || "buy") === "buy") return showFind(); return showMarketOld(sub); };
$("fgo").addEventListener("click", () => findGo(0));
$("fq2").addEventListener("keydown", e => { if (e.key === "Enter") findGo(0); });
["ftype", "fqual", "frar", "fext", "fsort2"].forEach(id => $(id).addEventListener("change", () => findGo(0)));
$("fadvt").addEventListener("click", () => $("fadv").classList.toggle("show"));
$("finv").addEventListener("click", () => post("goto/inventory"));
$("mytabs").querySelectorAll("span").forEach(s => s.addEventListener("click", () => { MY.tab = s.dataset.y; myRows(); }));
$("iback").addEventListener("click", itemBack);
$("ranges").querySelectorAll("span").forEach(s => s.addEventListener("click", () => { I.range = +s.dataset.r; $("ranges").querySelectorAll("span").forEach(x => x.classList.toggle("on", x === s)); drawChart(); }));
$("ist").addEventListener("change", e => { I.st = e.target.checked; if (I.st) I.sv = false; I.page = 0; itemChanged(); });
$("isv").addEventListener("change", e => { I.sv = e.target.checked; if (I.sv) I.st = false; I.page = 0; itemChanged(); });
$("ichart").addEventListener("mousemove", e => drawChart(e.offsetX));
$("ichart").addEventListener("mouseleave", () => drawChart());
["fq", "fpmin", "fpmax", "ffmin", "ffmax"].forEach(id => $(id).addEventListener("input", () => { I.page = 0; listings(); }));
$("fsort").addEventListener("change", () => { I.page = 0; listings(); });
$("bjump").addEventListener("click", () => window.scrollTo(0, $("ilist").getBoundingClientRect().top + window.scrollY - 70));
$("oopen").addEventListener("click", oformOpen);
$("oplace").addEventListener("click", orderPlace);
["oeach", "oqty"].forEach(id => $(id).addEventListener("input", oformUpdate));
$("bagree").addEventListener("change", e => { $("bgo").disabled = !e.target.checked; });
$("bgo").addEventListener("click", buyGo);
$("bclose").addEventListener("click", () => { if (!B.busy) { $("bnow").classList.remove("show"); delete $("bgo").dataset.done; } });
$("sagree").addEventListener("change", e => { $("sgo").disabled = !e.target.checked; });
$("spays").addEventListener("input", () => { const v = parseFloat($("spays").value); $("srecv").value = v > 0 ? (v / FEE).toFixed(2) : ""; });
$("srecv").addEventListener("input", () => { const v = parseFloat($("srecv").value); $("spays").value = v > 0 ? (v * FEE).toFixed(2) : ""; });
$("sgo").addEventListener("click", sellGo);
$("sclose").addEventListener("click", () => $("sellbox").classList.remove("show"));
window.addEventListener("resize", () => { if ($("ipage").style.display === "block") drawChart(); });
setInterval(() => { if ($("ipage").style.display === "block" && I.info) orders(); if ($("fpage").style.display === "block") { myMarket(); } }, 5000);
setInterval(() => feedTick(false), 7000);
setInterval(feedRender, 1000);
translate();
</script>
)LEEMITEM7";
