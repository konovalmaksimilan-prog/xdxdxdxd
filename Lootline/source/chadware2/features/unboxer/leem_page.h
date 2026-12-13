#pragma once

// Leem's page (features/unboxer/leem.cpp serves it): one HTML file, its order put in where it says /*LEEM_ORDER*/null.
// Lootline's own design in a classic dark store look - no other store's logo or text, no fields for cards or passwords:
// "Purchase" only tells Lootline to make the items on this PC.
inline constexpr const char* LEEM_PAGE = R"LEEMPAGE(<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Leem - Checkout</title>
<style>
:root {
  --bg: #1b2838; --bg-deep: #171d25; --header: #171a21; --panel: rgba(0, 0, 0, 0.22); --panel-line: rgba(255, 255, 255, 0.06);
  --text: #c6d4df; --dim: #8f98a0; --faint: #61686d; --white: #ffffff; --link: #66c0f4;
  --green-top: #75b022; --green-bottom: #588a1b; --green-hot-top: #8ed629; --green-hot-bottom: #6aa621;
  --blue-btn: rgba(103, 193, 245, 0.2); --red: #e5584c;
}
* { box-sizing: border-box; }
html, body { margin: 0; }
body {
  min-height: 100vh; color: var(--text); font: 14px/1.45 "Segoe UI", Arial, Helvetica, sans-serif;
  background: radial-gradient(ellipse 1200px 520px at 50% -120px, #2a475e 0%, rgba(42, 71, 94, 0) 70%), var(--bg);
}
a { color: var(--link); text-decoration: none; }

/* header */
.top { background: var(--header); border-bottom: 1px solid #000; }
.top-in { max-width: 980px; margin: 0 auto; padding: 0 16px; height: 64px; display: flex; align-items: center; gap: 34px; }
.brand { display: flex; align-items: center; gap: 10px; color: var(--white); }
.brand svg { width: 34px; height: 34px; }
.brand b { font-size: 22px; letter-spacing: 4px; font-weight: 700; }
.brand sup { font-size: 9px; color: var(--dim); letter-spacing: 1px; margin-left: 2px; }
.nav { display: flex; gap: 24px; flex: 1; }
.nav span { color: #dcdedf; font-size: 13px; letter-spacing: 1px; text-transform: uppercase; padding: 22px 0 19px; border-bottom: 3px solid transparent; cursor: pointer; transition: color .15s, border-color .15s; }
.nav span:hover { color: var(--white); border-bottom-color: rgba(255, 255, 255, 0.35); }
.nav span.on { color: var(--link); border-bottom-color: var(--link); cursor: default; }
.wallet { font-size: 12px; color: var(--dim); text-align: right; line-height: 1.3; }
.wallet b { display: block; color: #a4d007; font-size: 13px; }

/* page */
.page { max-width: 980px; margin: 0 auto; padding: 26px 16px 40px; }
.crumb { font-size: 12px; color: var(--dim); }
.crumb span { color: var(--link); }
h1 { margin: 6px 0 18px; font-size: 26px; font-weight: 400; color: var(--white); letter-spacing: 0.5px; }
.steps { display: flex; gap: 0; margin-bottom: 20px; font-size: 12px; text-transform: uppercase; letter-spacing: 1px; }
.step { flex: 1; padding: 9px 12px; background: rgba(0, 0, 0, 0.18); color: var(--faint); border-right: 2px solid var(--bg); }
.step.done { color: var(--dim); }
.step.done::before { content: "\2713  "; color: #a4d007; }
.step.on { background: linear-gradient(90deg, rgba(102, 192, 244, 0.25), rgba(102, 192, 244, 0.08)); color: var(--white); }
.grid { display: grid; grid-template-columns: minmax(0, 1fr) 300px; gap: 18px; align-items: start; }
@media (max-width: 760px) { .grid { grid-template-columns: 1fr; } .nav { display: none; } }
.box { background: var(--panel); border-top: 1px solid var(--panel-line); padding: 16px 18px; margin-bottom: 14px; }
.box h2 { margin: 0 0 12px; font-size: 13px; font-weight: 400; text-transform: uppercase; letter-spacing: 1.5px; color: var(--dim); }

/* the order's lines */
.line { display: flex; align-items: center; gap: 14px; padding: 10px 0; border-top: 1px solid var(--panel-line); }
.line:first-of-type { border-top: 0; }
.pic { width: 120px; height: 90px; flex: none; display: flex; align-items: center; justify-content: center;
  background: radial-gradient(circle at 50% 60%, rgba(255, 255, 255, 0.08), rgba(0, 0, 0, 0.25)); border-bottom: 3px solid var(--rarity, #4b5a69); }
.pic img { max-width: 108px; max-height: 82px; filter: drop-shadow(0 4px 6px rgba(0, 0, 0, 0.45)); }
.pic .none { color: var(--faint); font-size: 30px; }
.what { flex: 1; min-width: 0; }
.what .name { color: var(--white); font-size: 15px; }
.what .meta { color: var(--dim); font-size: 12px; margin-top: 3px; }
.what .no { color: var(--red); font-size: 12px; margin-top: 4px; }
.cost { text-align: right; color: #acdbf5; font-size: 15px; white-space: nowrap; }
.line.refused { opacity: 0.55; }
.line.refused .cost { text-decoration: line-through; color: var(--dim); }

/* payment */
.pay { display: flex; align-items: center; gap: 12px; padding: 12px; background: rgba(103, 193, 245, 0.08); border: 1px solid rgba(103, 193, 245, 0.35); }
.radio { width: 16px; height: 16px; border-radius: 50%; border: 2px solid var(--link); display: flex; align-items: center; justify-content: center; flex: none; }
.radio::after { content: ""; width: 8px; height: 8px; border-radius: 50%; background: var(--link); }
.pay .t { color: var(--white); }
.pay .s { color: var(--dim); font-size: 12px; }
.agree { display: flex; gap: 10px; align-items: flex-start; margin: 16px 0 6px; cursor: pointer; user-select: none; }
.agree input { margin-top: 3px; width: 15px; height: 15px; accent-color: var(--green-top); }
.agree small { display: block; color: var(--faint); font-size: 11px; margin-top: 2px; }

/* buttons */
.actions { display: flex; gap: 10px; margin-top: 16px; }
.btn { border: 0; border-radius: 2px; padding: 0 22px; height: 40px; font: inherit; font-size: 15px; cursor: pointer; }
.buy { color: #d2efa9; background: linear-gradient(to bottom, var(--green-top) 5%, var(--green-bottom) 95%); flex: 1; text-shadow: 1px 1px 0 rgba(0, 0, 0, 0.3); }
.buy:hover:not(:disabled) { color: var(--white); background: linear-gradient(to bottom, var(--green-hot-top) 5%, var(--green-hot-bottom) 95%); }
.buy:disabled { cursor: default; color: rgba(210, 239, 169, 0.45); background: linear-gradient(to bottom, rgba(117, 176, 34, 0.35), rgba(88, 138, 27, 0.35)); }
.cancel { color: var(--link); background: var(--blue-btn); }
.cancel:hover { color: var(--white); background: linear-gradient(-60deg, #417a9b 5%, #67c1f5 95%); }

/* summary */
.sum .row { display: flex; justify-content: space-between; padding: 5px 0; color: var(--dim); }
.sum .total { border-top: 1px solid var(--panel-line); margin-top: 8px; padding-top: 12px; color: var(--white); font-size: 18px; }
.sum .total b { font-weight: 400; color: #acdbf5; }
.sum .note { margin-top: 14px; padding: 10px 12px; background: rgba(164, 208, 7, 0.08); border-left: 3px solid #a4d007; font-size: 12px; color: var(--text); }
.secure { margin-top: 10px; display: flex; gap: 8px; align-items: center; font-size: 11px; color: var(--faint); }
.secure svg { width: 14px; height: 14px; flex: none; }

/* processing / done */
.state { display: none; text-align: center; padding: 50px 20px 30px; }
.state h2 { margin: 18px 0 8px; font-size: 26px; font-weight: 400; color: var(--white); text-transform: none; letter-spacing: 0; }
.state p { color: var(--dim); margin: 6px 0; }
.spin { width: 46px; height: 46px; margin: 0 auto; border-radius: 50%; border: 4px solid rgba(102, 192, 244, 0.2); border-top-color: var(--link); animation: turn 0.9s linear infinite; }
@keyframes turn { to { transform: rotate(360deg); } }
.tick { width: 74px; height: 74px; margin: 0 auto; border-radius: 50%; background: linear-gradient(to bottom, var(--green-top), var(--green-bottom)); display: flex; align-items: center; justify-content: center; animation: pop 0.45s cubic-bezier(.2,1.6,.4,1); box-shadow: 0 0 40px rgba(117, 176, 34, 0.45); }
.tick svg { width: 40px; height: 40px; }
.tick path { stroke-dasharray: 40; stroke-dashoffset: 40; animation: draw 0.4s 0.25s ease-out forwards; }
@keyframes pop { from { transform: scale(0.3); opacity: 0; } to { transform: scale(1); opacity: 1; } }
@keyframes draw { to { stroke-dashoffset: 0; } }
.fail { background: linear-gradient(to bottom, #e5584c, #a5352b); box-shadow: 0 0 40px rgba(229, 88, 76, 0.4); }
.got { display: flex; flex-wrap: wrap; justify-content: center; gap: 10px; margin: 22px auto 6px; max-width: 640px; }
.got .pic { width: 96px; height: 72px; }
.got .pic img { max-width: 86px; max-height: 64px; }

.foot { max-width: 980px; margin: 0 auto; padding: 18px 16px 30px; border-top: 1px solid rgba(255, 255, 255, 0.05); color: var(--faint); font-size: 11px; display: flex; justify-content: space-between; gap: 12px; flex-wrap: wrap; }
</style>
</head>
<body>
<div class="top"><div class="top-in">
  <div class="brand">
    <svg viewBox="0 0 40 40" aria-hidden="true">
      <defs><linearGradient id="lg" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#67c1f5"/><stop offset="1" stop-color="#1a6fb0"/></linearGradient></defs>
      <circle cx="20" cy="20" r="18" fill="url(#lg)"/>
      <path d="M14 10v20h13" fill="none" stroke="#fff" stroke-width="4" stroke-linecap="round" stroke-linejoin="round"/>
      <path d="M27.5 9.5l1.4 2.9 3.2.5-2.3 2.2.6 3.2-2.9-1.5-2.9 1.5.6-3.2-2.3-2.2 3.2-.5z" fill="#ffd66b"/>
    </svg>
    <b>LEEM</b><sup>BY LOOTLINE</sup>
  </div>
  <div class="nav"><span class="on" data-t="store" id="goStore">Store</span><span data-t="explore" id="goExplore" title="Random things to buy">Explore</span><span data-t="market" id="goMarket">Market</span><span data-t="games" id="goGames">Games</span></div>
  <div class="wallet" id="goWallet" title="Lootline Wallet"><span data-t="wallet">Lootline Wallet</span><b id="wbal">...</b></div>
</div></div>

<div class="page">
  <div class="crumb"><span data-t="store">Store</span> &gt; <span data-t="checkout">Checkout</span></div>
  <h1 data-t="title">Review + Purchase</h1>
  <div class="steps"><div class="step done" data-t="s1">Cart</div><div class="step done" data-t="s2">Payment</div><div class="step on" data-t="s3">Review</div></div>

  <div id="review" class="grid">
    <div>
      <div class="box"><h2 data-t="order">Your order</h2><div id="lines"></div></div>
      <div class="box">
        <h2 data-t="method">Payment method</h2>
        <div class="pay"><div class="radio"></div><div><div class="t" data-t="wallet">Lootline Wallet</div><div class="s" id="payNote" data-t="walletNote">Free - nothing is charged and nothing leaves this PC.</div></div></div>
        <div class="no" id="nothingSold" style="display:none;margin:14px 0 4px" data-t="nothingSold">Leem can't sell anything in this order: passes and Prime only unlock on Valve's side, so there's nothing to agree to or buy here. Cancel closes this window.</div>
        <label class="agree"><input type="checkbox" id="agree"><span><span data-t="agree">I agree to the terms of the Leem Subscriber Agreement.</span><small data-t="agreeNote">The short version: it's free, it's local, and the items are Lootline's - only you can see them.</small></span></label>
        <div class="actions"><button class="btn buy" id="buy" disabled data-t="purchase">Purchase</button><button class="btn cancel" id="cancel" data-t="cancel">Cancel</button></div>
      </div>
    </div>
    <div>
      <div class="box sum">
        <h2 data-t="summary">Order summary</h2>
        <div class="row"><span data-t="items">Items</span><span id="count"></span></div>
        <div class="row"><span data-t="subtotal">Subtotal</span><span id="subtotal"></span></div>
        <div class="row"><span data-t="tax">Tax</span><span>-</span></div>
        <div class="row total"><span data-t="total">Total</span><b id="total"></b></div>
        <div class="note" data-t="deliver">Delivered to your CS2 inventory the moment you press Purchase.</div>
        <div class="secure"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M12 2l8 3v6c0 5-3.4 9.4-8 11-4.6-1.6-8-6-8-11V5z" fill="none" stroke="#61686d" stroke-width="2"/></svg><span data-t="local">Served by Lootline on this PC - no internet involved.</span></div>
      </div>
      <button class="btn cancel more" id="exploreBtn" data-t="exploreMore">Explore more</button>
    </div>
  </div>

  <div id="busy" class="state box"><div class="spin"></div><h2 data-t="busy">Processing your purchase...</h2><p data-t="busyNote">Lootline is putting the items in your inventory.</p></div>
  <div id="done" class="state box"><div class="tick"><svg viewBox="0 0 40 40"><path d="M9 21l7 7 15-16" fill="none" stroke="#fff" stroke-width="5" stroke-linecap="round" stroke-linejoin="round"/></svg></div>
    <h2 data-t="thanks">Thank you for your purchase!</h2><p data-t="thanksNote">Your items are waiting in CS2's inventory.</p><div class="got" id="got"></div><p id="closing"></p>
    <div class="actions" style="justify-content:center"><button class="btn buy" id="exploreDone" style="flex:none" data-t="exploreMore">Explore more</button><button class="btn cancel" id="close" data-t="close">Close</button></div></div>
  <div id="failed" class="state box"><div class="tick fail"><svg viewBox="0 0 40 40"><path d="M12 12l16 16M28 12L12 28" fill="none" stroke="#fff" stroke-width="5" stroke-linecap="round"/></svg></div>
    <h2 data-t="failedTitle">Something went wrong</h2><p id="why"></p>
    <div class="actions" style="justify-content:center"><button class="btn cancel" id="close2" data-t="close">Close</button></div></div>
</div>

)LEEMPAGE" R"LEEMPAGE(<style>
/* Explore more */
.xpage { display: none; }
.more { width: 100%; }
.xhero { display: flex; align-items: flex-end; justify-content: space-between; gap: 16px; flex-wrap: wrap; margin-bottom: 12px; }
.xhero h1 { margin: 6px 0 4px; }
.xhero p { margin: 0; color: var(--dim); font-size: 13px; max-width: 620px; }
.shuffle { display: inline-flex; align-items: center; gap: 8px; }
.shuffle svg { width: 16px; height: 16px; }
.shuffle.turning svg { animation: turn 0.7s linear infinite; }
.chips { display: flex; gap: 8px; flex-wrap: wrap; margin: 4px 0 16px; }
.chip { padding: 7px 14px; font-size: 13px; color: var(--text); background: rgba(0, 0, 0, 0.25); border: 1px solid var(--panel-line); border-radius: 2px; cursor: pointer; user-select: none; transition: background .15s, color .15s, border-color .15s; }
.chip:hover { color: var(--white); background: rgba(103, 193, 245, 0.12); }
.chip.on { color: var(--white); background: linear-gradient(90deg, rgba(102, 192, 244, 0.35), rgba(102, 192, 244, 0.12)); border-color: rgba(102, 192, 244, 0.6); }
.xgrid { display: grid; grid-template-columns: repeat(auto-fill, minmax(168px, 1fr)); gap: 12px; }
.xmore { display: none; margin: 16px 0 104px; }
.card { position: relative; background: linear-gradient(180deg, rgba(255, 255, 255, 0.04), rgba(0, 0, 0, 0.2)); border: 1px solid var(--panel-line); cursor: pointer; animation: rise 0.35s ease-out both; transition: transform .15s, border-color .15s, box-shadow .15s; }
.card:hover { transform: translateY(-3px); border-color: rgba(255, 255, 255, 0.18); box-shadow: 0 10px 24px rgba(0, 0, 0, 0.35); }
.card .pic { width: 100%; height: 118px; }
.card .pic img { max-width: 150px; max-height: 104px; transition: transform .2s; }
.card:hover .pic img { transform: scale(1.06); }
.card .info { padding: 9px 10px 10px; }
.card .n { color: var(--white); font-size: 13px; line-height: 1.3; height: 34px; overflow: hidden; }
.card .s { color: var(--dim); font-size: 11px; margin-top: 3px; white-space: nowrap; overflow: hidden; text-overflow: ellipsis; }
.card .row { display: flex; align-items: center; justify-content: space-between; margin-top: 8px; gap: 6px; }
.card .p { color: #acdbf5; font-size: 14px; white-space: nowrap; }
.card .add { font-size: 10px; color: var(--link); text-transform: uppercase; letter-spacing: 1px; text-align: right; }
.card .badge { position: absolute; top: 8px; right: 8px; width: 22px; height: 22px; border-radius: 50%; background: #a4d007; color: #1b2838; font-weight: 700; font-size: 13px; display: none; align-items: center; justify-content: center; }
.card.sel { border-color: #a4d007; box-shadow: 0 0 0 1px #a4d007, 0 0 22px rgba(164, 208, 7, 0.25); }
.card.sel .add { color: #a4d007; }
.card.sel .badge { display: flex; }
.card.owned { opacity: 0.5; cursor: default; }
.card.owned:hover { transform: none; box-shadow: none; }
.card.owned .add { color: var(--dim); }
.skel { height: 198px; border: 1px solid var(--panel-line); background: linear-gradient(90deg, rgba(255, 255, 255, 0.03) 25%, rgba(255, 255, 255, 0.08) 37%, rgba(255, 255, 255, 0.03) 63%); background-size: 400% 100%; animation: shimmer 1.2s ease-in-out infinite; }
@keyframes shimmer { 0% { background-position: 100% 50%; } 100% { background-position: 0 50%; } }
@keyframes rise { from { opacity: 0; transform: translateY(8px); } to { opacity: 1; transform: none; } }
.empty { grid-column: 1 / -1; color: var(--dim); padding: 40px 0; text-align: center; }
.xdone { display: none; align-items: center; gap: 14px; margin-bottom: 14px; padding: 12px 16px; background: rgba(164, 208, 7, 0.08); border-left: 3px solid #a4d007; }
.xdone.fail { background: rgba(229, 88, 76, 0.08); border-left-color: var(--red); }
.xdone .thumbs { display: flex; gap: 6px; flex-wrap: wrap; }
.cart { position: fixed; left: 0; right: 0; bottom: 0; z-index: 5; background: rgba(23, 26, 33, 0.97); border-top: 1px solid #000; box-shadow: 0 -8px 24px rgba(0, 0, 0, 0.35); transform: translateY(105%); transition: transform .25s; }
.cart.show { transform: none; }
.cart-in { max-width: 980px; margin: 0 auto; padding: 12px 16px; display: flex; align-items: center; gap: 16px; }
.thumbs { display: flex; gap: 6px; flex: 1; min-width: 0; overflow: hidden; }
.thumbs .pic { width: 54px; height: 40px; border-bottom-width: 2px; }
.thumbs .pic img { max-width: 48px; max-height: 36px; }
.cart .total { text-align: right; white-space: nowrap; color: var(--dim); font-size: 12px; }
.cart .total b { display: block; color: var(--white); font-size: 17px; font-weight: 400; }
.cart .buy { flex: none; min-width: 170px; }
</style>
<div class="page xpage" id="xpage">
  <div class="crumb"><span data-t="store">Store</span> &gt; <span id="xcrumb" data-t="explore">Explore</span></div>
  <div class="xhero" id="xhero"><div><h1 id="xtitle" data-t="exploreTitle">Explore more</h1><p id="xnote" data-t="exploreNote">Random finds from all of CS2, priced by Lootline's price list. Pick what you like and buy it - free, like everything here.</p></div>
    <button class="btn cancel shuffle" id="shuffle"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M20 12a8 8 0 1 1-2.3-5.6M20 4v5h-5" fill="none" stroke="currentColor" stroke-width="2.4" stroke-linecap="round" stroke-linejoin="round"/></svg><span data-t="shuffle">Shuffle</span></button></div>
  <div class="chips" id="chips"></div>
  <div class="xdone" id="xdone"></div>
  <div class="xgrid" id="xgrid"></div>
  <button class="btn cancel more xmore" id="xmore" data-t="showMore">Show more</button>
  <div id="xend"></div>
</div>
<div class="cart" id="cart"><div class="cart-in"><div class="thumbs" id="thumbs"></div><div class="total"><span id="cartCount"></span><b id="cartTotal"></b></div><button class="btn buy" id="xbuy" data-t="buyNow">Buy now</button></div></div>

<div class="foot"><span data-t="foot1">Leem is Lootline's own store window. Nothing is bought and nothing is sent anywhere.</span><span>Lootline</span></div>

)LEEMPAGE" R"LEEMPAGE(<script>
const ORDER = /*LEEM_ORDER*/null;
const RU = {
  store: "Магазин", inventory: "Инвентарь", lootline: "Lootline", wallet: "Кошелёк Lootline", free: "Бесплатно", checkout: "Оформление",
  title: "Проверка и покупка", s1: "Корзина", s2: "Оплата", s3: "Проверка", order: "Ваш заказ", method: "Способ оплаты",
  walletNote: "Бесплатно - ничего не списывается и ничего не уходит с этого ПК.",
  agree: "Я принимаю условия Соглашения подписчика Leem.", agreeNote: "Коротко: это бесплатно, всё на этом ПК, предметы - Lootline, их видите только вы.",
  purchase: "Купить", cancel: "Отмена", summary: "Итог заказа", items: "Предметов", subtotal: "Сумма", tax: "Налог", total: "Итого",
  deliver: "Попадут в ваш инвентарь CS2 сразу после нажатия «Купить».", local: "Страницу показывает Lootline на этом ПК - без интернета.",
  busy: "Обработка покупки...", busyNote: "Lootline кладёт предметы в ваш инвентарь.", thanks: "Спасибо за покупку!",
  thanksNote: "Предметы уже ждут в инвентаре CS2.", close: "Закрыть", failedTitle: "Что-то пошло не так",
  foot1: "Leem - собственный магазин Lootline. Ничего не покупается и никуда не отправляется.", qty: "Кол-во", closing: "Окно закроется через %s с",
  notSold: "Leem это не продаёт", cancelled: "Покупка отменена.",
  nothingSold: "В этом заказе Leem ничего не может продать: пропуска и Prime открываются только на стороне Valve, поэтому соглашаться и покупать здесь нечего. «Отмена» закроет окно.",
  explore: "Обзор", exploreMore: "Смотреть ещё", exploreTitle: "Ещё товары", shuffle: "Перемешать", buyNow: "Купить",
  exploreNote: "Случайные находки со всего CS2 по ценам из списка Lootline. Выберите что нравится и купите - бесплатно, как и всё здесь.",
  catRandom: "Всё подряд", catSkins: "Скины", catGold: "Ножи и перчатки", catCases: "Кейсы", catStickers: "Наклейки", catCharms: "Брелоки",
  addCart: "В корзину", inCart: "В корзине", owned: "В инвентаре", inCartN: "В корзине: %s", buyN: "Купить (%s)", busyBuy: "Покупка...",
  boughtN: "Куплено: %s - уже в инвентаре CS2.", noAnswer: "Lootline не ответил - CS2 ещё запущена?", nothing: "Здесь ничего не нашлось - попробуйте другое.",
  notListed: "нет цены", showMore: "Показать ещё", loadingMore: "Ищем ещё..."
};
const t = (key, en) => (ORDER && ORDER.lang === "ru" && RU[key]) ? RU[key] : en;
const base = location.pathname.replace(/\/$/, "");

function esc(s) { return String(s).replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c])); }

function translate() {
  document.querySelectorAll("[data-t]").forEach(el => { const k = el.getAttribute("data-t"); if (ORDER && ORDER.lang === "ru" && RU[k]) el.textContent = RU[k]; });
  if (ORDER && ORDER.lang === "ru") document.documentElement.lang = "ru";
}

// the review shows CS2's store order ("order") or Explore's cart ("cart"); orderView: where the order's own page is
let MODE = "order", orderView = "review";

function lines() {
  if (MODE === "cart") return [...X.cart.values()].map(c => ({ name: c.it.name, sub: c.it.sub, price: c.it.price, rarity: c.it.rarity, count: 1, src: c.src }));
  return ORDER ? ORDER.lines : [];
}

function picture(line, i) {
  if (MODE === "cart") return line.src ? '<img src="' + line.src + '" alt="" onerror="xretry(this)">' : '<span class="none">&#9733;</span>';
  return line.img ? '<img src="' + base + '/img/' + i + '" alt="">' : '<span class="none">&#9733;</span>';
}

function render() {
  if (!ORDER) { document.getElementById("lines").innerHTML = "<p>No order.</p>"; return; }
  let html = "", count = 0;
  lines().forEach((line, i) => {
    const refused = !!line.refused;
    if (!refused) count += line.count;
    html += '<div class="line' + (refused ? " refused" : "") + '" style="--rarity:' + esc(line.rarity || "#4b5a69") + '">' +
      '<div class="pic">' + picture(line, i) + '</div>' +
      '<div class="what"><div class="name">' + esc(line.name) + '</div>' +
      '<div class="meta">' + (MODE === "cart" ? esc(line.sub || "") : esc(t("qty", "Quantity")) + ': ' + line.count) + '</div>' +
      (refused ? '<div class="no">' + esc(t("notSold", "Leem doesn't sell this")) + ' - ' + esc(line.refused) + '</div>' : "") + '</div>' +
      '<div class="cost">' + esc(line.price || (MODE === "cart" ? t("notListed", "not listed") : "")) + '</div></div>';
  });
  const total = MODE === "cart" ? money([...X.cart.values()].reduce((sum, c) => sum + (c.it.value || 0), 0)) : (ORDER.total || "");
  document.getElementById("lines").innerHTML = html;
  document.getElementById("count").textContent = count;
  document.getElementById("subtotal").textContent = total;
  document.getElementById("total").textContent = total;
  window.__sellable = count;
  // nothing it can sell (a pass, Prime): say so where the agree box is, instead of a box that does nothing
  const none = !count && lines().length > 0;
  document.getElementById("nothingSold").style.display = none ? "block" : "none";
  document.getElementById("agree").closest(".agree").style.display = none ? "none" : "";
  if (none) { document.getElementById("agree").checked = false; document.getElementById("buy").disabled = true; }
}

function show(id) {
  ["review", "busy", "done", "failed"].forEach(x => { const el = document.getElementById(x); el.style.display = x === id ? (x === "review" ? "grid" : "block") : "none"; });
  document.querySelector(".steps").style.display = id === "review" ? "flex" : "none";
}

async function post(what) {
  try { const r = await fetch(base + "/" + what, { method: "POST" }); return r.ok; } catch (e) { return false; }
}

async function waitDone() {
  for (let i = 0; i < 100; ++i) {
    await new Promise(r => setTimeout(r, 300));
    try {
      const s = await (await fetch(base + "/state", { cache: "no-store" })).json();
      if (s.state === "done") { wallet(); return finished(true, s.message); }
      if (s.state === "failed") return finished(false, s.message);
    } catch (e) { }
  }
  finished(false, "Lootline didn't answer.");
}

function finished(ok, message, bought) {
  if (MODE === "order") orderView = ok ? "done" : "failed";
  if (!ok) { document.getElementById("why").textContent = message || ""; show("failed"); return; }
  let got = "";
  (bought || lines()).forEach((line, i) => { if (!line.refused) got += '<div class="pic" style="--rarity:' + esc(line.rarity || "#4b5a69") + '">' + picture(line, i) + '</div>'; });
  document.getElementById("got").innerHTML = got;
  show("done");
  // the cart's checkout: no closing by itself (more shopping is a click away)
  if (MODE === "cart") { document.getElementById("closing").textContent = message || ""; return; }
  let left = 8;
  const tickText = () => { document.getElementById("closing").textContent = t("closing", "This window closes in %s s").replace("%s", left); };
  tickText();
  window.__closeTimer = setInterval(() => { if (--left <= 0) { clearInterval(window.__closeTimer); window.close(); } else tickText(); }, 1000);
}

)LEEMPAGE" R"LEEMPAGE(/* ── Explore more ── */
const CATS = [["random", "catRandom", "Random"], ["skins", "catSkins", "Skins"], ["gold", "catGold", "Knives & Gloves"], ["cases", "catCases", "Cases"], ["stickers", "catStickers", "Stickers"], ["charms", "catCharms", "Charms"]];
// cart: "list:index" -> { b, i, it (the card's data), src (its loaded picture) } - it keeps things across categories
const X = { cat: "random", batch: 0, items: [], cart: new Map(), owned: new Set(), busy: false, cur: "USD", asked: 0, loadingMore: false, full: false };
const key = i => X.batch + ":" + i;
const $ = id => document.getElementById(id);
const sleep = ms => new Promise(r => setTimeout(r, ms));

function money(v) {
  try { return new Intl.NumberFormat(ORDER && ORDER.lang === "ru" ? "ru-RU" : "en-US", { style: "currency", currency: X.cur }).format(v); }
  catch (e) { return v.toFixed(2); }
}

// a card's picture: Lootline makes them a few a frame after the list - one not made yet answers 404, asked again shortly
function xsrc(b, i) { return base + '/ximg/' + b + '/' + i + '?b=' + b; }
function xpic(it, i) { return '<img src="' + xsrc(X.batch, i) + '" alt="" onerror="xretry(this)">'; }
function xretry(img) {
  const n = +(img.dataset.n || 0);
  if (n >= 40) { img.replaceWith(Object.assign(document.createElement("span"), { className: "none", innerHTML: "&#9733;" })); return; }
  img.dataset.n = n + 1;
  setTimeout(() => { img.src = img.src.replace(/&r=\d+$/, "") + "&r=" + (n + 1); }, 250 + n * 40);
}

function chips() {
  $("chips").innerHTML = CATS.map(c => '<span class="chip' + (c[0] === X.cat ? " on" : "") + '" data-c="' + c[0] + '">' + esc(t(c[1], c[2])) + '</span>').join("");
  $("chips").querySelectorAll(".chip").forEach(el => el.addEventListener("click", () => load(el.dataset.c)));
}

function cardHtml(it, i, still) {
  const owned = X.owned.has(key(i)), sel = X.cart.has(key(i));
  const add = owned ? t("owned", "In your inventory") : sel ? t("inCart", "In cart") : t("addCart", "Add to cart");
  return '<div class="card' + (sel ? " sel" : "") + (owned ? " owned" : "") + '" data-i="' + i + '" style="' + (still ? "animation:none" : "animation-delay:" + Math.min(i * 22, 500) + "ms") + '">' +
    '<div class="badge">&#10003;</div><div class="pic" style="--rarity:' + esc(it.rarity || "#4b5a69") + '">' + xpic(it, i) + '</div>' +
    '<div class="info"><div class="n">' + esc(it.name) + '</div><div class="s">' + esc(it.sub || "") + '</div>' +
    '<div class="row"><span class="p">' + esc(it.price || t("notListed", "not listed")) + '</span><span class="add">' + esc(add) + '</span></div></div></div>';
}

// the cards from `from` on, added under the ones there (the ones there keep their pictures)
function grid(from) {
  if (!X.items.length) { $("xgrid").innerHTML = '<div class="empty">' + esc(t("nothing", "Nothing found here - try another one.")) + '</div>'; return; }
  if (!from) $("xgrid").innerHTML = "";
  $("xgrid").insertAdjacentHTML("beforeend", X.items.slice(from || 0).map((it, k) => cardHtml(it, (from || 0) + k, false)).join(""));
  // like a store: the card opens its market page, its "Add to cart" button puts it in the cart
  $("xgrid").querySelectorAll(".card:not([data-on])").forEach(el => { el.dataset.on = "1"; el.addEventListener("click", e => e.target.closest(".add") ? pick(+el.dataset.i) : openItem(+el.dataset.i)); });
  $("xmore").style.display = X.full ? "none" : "block";
}

// one card's state (in the cart / yours now) without drawing it again
function refresh(i) {
  const el = $("xgrid").querySelector('.card[data-i="' + i + '"]');
  if (!el) return;
  const owned = X.owned.has(key(i)), sel = X.cart.has(key(i));
  el.classList.toggle("sel", sel); el.classList.toggle("owned", owned);
  el.querySelector(".add").textContent = owned ? t("owned", "In your inventory") : sel ? t("inCart", "In cart") : t("addCart", "Add to cart");
}

function pick(i) {
  const k = key(i);
  if (X.busy || X.owned.has(k)) return;
  if (X.cart.has(k)) X.cart.delete(k);
  else {
    // its picture as the card has it (an older list's isn't served any more: the page keeps what it loaded)
    const img = $("xgrid").querySelector('.card[data-i="' + i + '"] img');
    const src = img && img.complete && img.naturalWidth ? (img.currentSrc || img.src) : xsrc(X.batch, i);
    X.cart.set(k, { b: X.batch, i: i, it: X.items[i], src: src });
  }
  refresh(i);
  cart();
}

// the page's end: more of the same category, added below
async function more() {
  if (X.busy || X.loadingMore || X.full || !X.batch) return;
  if (X.stale) { X.stale = false; return load(X.cat); }   // an item page since: the server's list is that one's
  X.loadingMore = true;
  $("xmore").textContent = t("loadingMore", "Finding more...");
  const batch = X.batch, had = X.items.length;
  let r = null;
  try { r = await (await fetch(base + "/explore-more", { method: "POST" })).json(); } catch (e) { }
  for (let i = 0; r && r.ok && i < 80; ++i) {
    await sleep(200);
    if (batch !== X.batch) break;
    let s = null;
    try { s = await (await fetch(base + "/explore-state", { cache: "no-store" })).json(); } catch (e) { continue; }
    if (s.batch !== batch) break;
    if (s.version !== r.version && s.items && s.items.length > had) { X.items = s.items; X.full = !!s.full; grid(had); break; }
  }
  X.loadingMore = false;
  $("xmore").textContent = t("showMore", "Show more");
}

function cart() {
  const picks = [...X.cart.values()];
  const ip = document.getElementById("ipage");   // the item page has the cart too
  $("cart").classList.toggle("show", picks.length > 0 && ($("xpage").style.display === "block" || (ip && ip.style.display === "block")));
  $("thumbs").innerHTML = picks.slice(-12).map(c => '<div class="pic" title="' + esc(c.it.name) + '" style="--rarity:' + esc(c.it.rarity || "#4b5a69") + '"><img src="' + c.src + '" alt="" onerror="xretry(this)"></div>').join("");
  $("cartCount").textContent = t("inCartN", "In cart: %s").replace("%s", picks.length);
  $("cartTotal").textContent = money(picks.reduce((sum, c) => sum + (c.it.value || 0), 0));
  $("xbuy").disabled = X.busy || !picks.length;
  $("xbuy").textContent = X.busy ? t("busyBuy", "Buying...") : t("buyN", "Buy now (%s)").replace("%s", picks.length);
}

async function load(cat) {
  if (X.busy) return;
  LIST.owner = "x"; X.stale = false;
  X.cat = cat; chips(); cart();   // the cart stays
  $("xdone").style.display = "none";
  $("xgrid").innerHTML = '<div class="skel"></div>'.repeat(15);
  $("xmore").style.display = "none";
  $("shuffle").classList.add("turning");
  const asked = ++X.asked;
  let batch = 0;
  try { const r = await (await fetch(base + "/explore/" + cat, { method: "POST" })).json(); batch = r.batch || 0; } catch (e) { }
  for (let i = 0; batch && i < 120; ++i) {
    await sleep(200);
    if (asked !== X.asked) return;   // another chip / shuffle since
    let s = null;
    try { s = await (await fetch(base + "/explore-state", { cache: "no-store" })).json(); } catch (e) { continue; }
    if (s.batch !== batch) return;
    if (s.ready) { X.batch = batch; X.items = s.items || []; X.full = !!s.full; X.cur = s.currency || X.cur; grid(0); $("shuffle").classList.remove("turning"); return; }
  }
  if (asked !== X.asked) return;
  $("xgrid").innerHTML = '<div class="empty">' + esc(t("noAnswer", "Lootline didn't answer - is CS2 still running?")) + '</div>';
  $("shuffle").classList.remove("turning");
}

// "Buy now": the cart on the checkout page, like a store purchase (Purchase / Cancel there)
function openCheckout() {
  if (X.busy || !X.cart.size) return;
  MODE = "cart";
  $("xpage").style.display = "none"; $("cart").classList.remove("show");
  document.querySelector(".page:not(.xpage)").style.display = "block";
  $("agree").checked = false; $("buy").disabled = true;
  render(); show("review");
  window.scrollTo(0, 0);
}

// the checkout's Purchase: the cart bought, from whichever lists its things came
async function buyCart() {
  const picks = [...X.cart.values()];
  const bought = lines();
  X.busy = true;
  let ok = await post("xbuy/" + picks.map(c => c.b + ":" + c.i).join(",")), state = null;
  for (let i = 0; ok && i < 100; ++i) {
    await sleep(300);
    try { const s = await (await fetch(base + "/explore-state", { cache: "no-store" })).json(); if (s.buy === "done" || s.buy === "failed") { state = s; break; } } catch (e) { }
  }
  X.busy = false;
  wallet();
  if (state && state.buy === "done") {
    picks.forEach(c => X.owned.add(c.b + ":" + c.i)); X.cart.clear();
    X.items.forEach((_, i) => refresh(i)); cart();
    finished(true, state.message || t("boughtN", "Bought %s - they're waiting in CS2's inventory.").replace("%s", picks.length), bought);
  } else {
    finished(false, (state && state.message) || t("noAnswer", "Lootline didn't answer - is CS2 still running?"));
  }
}

function showExplore() {
  if (window.__closeTimer) { clearInterval(window.__closeTimer); window.__closeTimer = 0; $("closing").textContent = ""; }
  if (X.busy) return;
  hideExtra(); marketMode(false);
  document.querySelector(".page:not(.xpage)").style.display = "none";
  $("xpage").style.display = "block";
  navOn("goExplore");
  const away = X.cat === "market" || X.cat === "store";   // back from Market -> Buy / the Store: Explore's own list again
  if (away) X.cat = "random";
  if ((!X.batch && !X.asked) || LIST.owner !== "x" || away) { chips(); load(X.cat); }
  cart();   // the cart bar back with what's in it
  window.scrollTo(0, 0);
}

function showStore() {
  if (X.busy) return;
  if (!ORDER || !ORDER.lines.length) return showShop();   // opened from the menu: Lootline's own store (cases, keys)
  MODE = "order";
  hideExtra();
  $("xpage").style.display = "none"; $("cart").classList.remove("show");
  document.querySelector(".page:not(.xpage)").style.display = "block";
  navOn("goStore");
  render(); show(orderView);
}

document.getElementById("agree").addEventListener("change", e => { document.getElementById("buy").disabled = !e.target.checked || !window.__sellable; });
document.getElementById("buy").addEventListener("click", async () => {
  document.getElementById("buy").disabled = true;
  show("busy");
  if (MODE === "cart") return buyCart();
  if (await post("buy")) waitDone(); else finished(false, "Lootline didn't answer.");
});
document.getElementById("cancel").addEventListener("click", async () => {
  if (MODE === "cart") return showExplore();   // the cart's checkout: back to Explore, the cart as it was
  await post("cancel"); window.close(); document.getElementById("why").textContent = t("cancelled", "The purchase was cancelled."); show("failed");
});
document.getElementById("close").addEventListener("click", () => { if (MODE === "cart") showExplore(); else window.close(); });
document.getElementById("close2").addEventListener("click", () => { if (MODE === "cart") showExplore(); else window.close(); });
// Explore more
$("goExplore").addEventListener("click", showExplore);
$("goStore").addEventListener("click", showStore);
$("exploreBtn").addEventListener("click", showExplore);
$("exploreDone").addEventListener("click", showExplore);
$("shuffle").addEventListener("click", () => load(X.cat));
$("xbuy").addEventListener("click", openCheckout);
$("xmore").addEventListener("click", more);
// a long page: more comes by itself when you scroll near its end
try { new IntersectionObserver(e => { if (e.some(x => x.isIntersecting) && $("xpage").style.display === "block") more(); }, { rootMargin: "600px" }).observe($("xend")); } catch (e) { }

</script>
<!--LEEM_MORE-->
</body>
</html>
)LEEMPAGE";
