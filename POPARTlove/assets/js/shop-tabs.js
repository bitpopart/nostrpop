/* Quick tabs on the Shop page: All, Cards, Stickers, Prints, T-shirts, Merch, POPpins, Downloads. */
(function () {
  var bar = document.getElementById("shop-tabs");
  if (!bar) return;
  var tabs = [].slice.call(bar.querySelectorAll("[data-tab]"));
  var groups = [].slice.call(document.querySelectorAll("[data-cat]"));
  var HASH = { stickers: "stickers", prints: "prints", tees: "tshirts", tshirts: "tshirts", poppins: "poppins", products: "merch", merch: "merch", digital: "downloads", free: "downloads", downloads: "downloads", cards: "cards" };

  function show(tab, keepHash) {
    tabs.forEach(function (b) { b.setAttribute("aria-pressed", b.getAttribute("data-tab") === tab ? "true" : "false"); });
    groups.forEach(function (g) { g.classList.toggle("shop-off", tab !== "all" && g.getAttribute("data-cat") !== tab); });
    if (!keepHash) { try { history.replaceState(null, "", tab === "all" ? location.pathname : "#" + tab); } catch (e) {} }
  }
  tabs.forEach(function (b) {
    b.addEventListener("click", function () {
      show(b.getAttribute("data-tab"));
      var top = bar.getBoundingClientRect().top + window.scrollY - 70;
      if (window.scrollY > top) window.scrollTo({ top: top, behavior: "smooth" });
    });
  });

  /* The Merch tab only appears when there are saved products. */
  var wrap = document.querySelector("[data-shop-wrap]"), merch = bar.querySelector('[data-tab="merch"]');
  function syncMerch() { if (wrap && merch) { merch.hidden = wrap.hidden; if (wrap.hidden && merch.getAttribute("aria-pressed") === "true") show("all"); } }
  if (wrap && window.MutationObserver) new MutationObserver(syncMerch).observe(wrap, { attributes: true, attributeFilter: ["hidden"] });
  syncMerch();

  /* Old links such as /shop/#stickers or /shop/#tees open the matching tab. */
  function fromHash() {
    var h = decodeURIComponent((location.hash || "").slice(1)).toLowerCase();
    if (!h) return;
    var tab = HASH[h];
    if (!tab) return;
    if (tab === "merch" && wrap && wrap.hidden) return;
    show(tab, true);
    var t = document.getElementById(h);
    setTimeout(function () { (t && !t.closest(".shop-off") ? t : bar).scrollIntoView({ block: "start" }); }, 60);
  }
  fromHash();
  window.addEventListener("hashchange", fromHash);
})();
