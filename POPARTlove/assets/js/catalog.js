/* Stickers and Prints pages: show the items saved in the admin. Without items the draft designs stay. */
(function () {
  var grids = document.querySelectorAll("[data-kind]");
  var latest = document.querySelector("[data-latest]");
  if (!grids.length && !latest) return;
  function el(tag, cls, text) { var e = document.createElement(tag); if (cls) e.className = cls; if (text) e.textContent = text; return e; }

  function card(it, kind) {
    var a = el("article", "card");
    if (it.image) {
      var f = el("figure"), img = document.createElement("img");
      img.src = it._src || ("/api/event-image?id=" + encodeURIComponent(it.id) + "&v=" + (it.imv || 0));
      img.alt = it.title; img.width = 400; img.height = 400; img.loading = "lazy";
      f.appendChild(img); a.appendChild(f);
    }
    var b = el("div", "body"), tags = el("div", "tags");
    var soon = it.status === "coming-soon";
    tags.appendChild(el("span", "tag " + (soon ? "soon" : "stock ok"), soon ? "Coming soon" : "Available"));
    if (it.price) tags.appendChild(el("span", "tag", it.price));
    b.appendChild(tags);
    b.appendChild(el("h3", "", it.title));
    if (it.description) b.appendChild(el("p", "", it.description));
    if (it.digital && it.file) tags.appendChild(el("span", "tag", "Digital file"));
    if (!soon && it.url) { var l = el("a", "btn", it.digital === "paid" ? "Buy digital file" : /^https:\/\/(buy|checkout)\.stripe\.com\//i.test(it.url) ? "Pay with card" : kind === "shop" ? "View product" : "Buy"); l.href = it.url; l.target = "_blank"; l.rel = "noopener"; b.appendChild(l); }
    if (it.digital === "free" && it.file) { var d = el("a", "btn yellow", "Download to print"); d.href = it._href || ("/api/file?id=" + encodeURIComponent(it.id)); d.setAttribute("download", it.fname || ""); b.appendChild(d); }
    if (it.digital === "paid" && it.file) { var h = el("a", "", "Bought it? Enter your download code"); h.href = "/shop/#digital"; b.appendChild(h); }
    a.appendChild(b);
    return a;
  }
  function render(grid, list) {
    if (!list.length) return;
    grid.innerHTML = "";
    list.forEach(function (it) { grid.appendChild(card(it, grid.getAttribute("data-kind"))); });
    var n = grid.parentNode.querySelector("[data-catalog-notice]");
    if (n) n.hidden = true;
    if (list.some(function (it) { return /^https:\/\/(buy|checkout)\.stripe\.com\//i.test(it.url || ""); })) { var pp = document.getElementById("pay"); if (pp) pp.hidden = false; }
    var w = grid.closest("[data-shop-wrap]"); if (w) w.hidden = false;
  }
  window.PopartCatalog = { render: function (kind, list) { grids.forEach(function (g) { if (g.getAttribute("data-kind") === kind) render(g, list); }); } };
  // Home page: the newest shop products, stickers and prints together. The admin gives every item an id
  // made of one letter and the time it was added, so the id tells which is newest.
  if (latest) {
    var kinds = ["shop", "stickers", "prints"];
    Promise.all(kinds.map(function (kind) {
      return fetch("/api/catalog?kind=" + kind).then(function (r) { return r.ok ? r.json() : []; }).catch(function () { return []; })
        .then(function (l) { return l.map(function (it, i) { var t = /^[msp][0-9a-z]{7,9}$/.test(it.id) ? parseInt(it.id.slice(1), 36) : 0; return { it: it, kind: kind, t: t, i: i }; }); });
    })).then(function (r) {
      var all = [].concat(r[0], r[1], r[2]).sort(function (a, b) { return b.t - a.t || a.i - b.i; }).slice(0, Number(latest.getAttribute("data-latest")) || 4);
      if (!all.length) return;
      latest.innerHTML = "";
      all.forEach(function (x) { latest.appendChild(card(x.it, x.kind)); });
      var text = document.getElementById("latest-text"); if (text) text.textContent = "The latest products in the shop.";
    });
  }
  grids.forEach(function (grid) {
    var kind = grid.getAttribute("data-kind");
    fetch("/api/catalog?kind=" + kind).then(function (r) { if (!r.ok) throw new Error("no"); return r.json(); }).then(function (l) { render(grid, l); }).catch(function () { if (window.POPART_DEMO_CATALOG) render(grid, window.POPART_DEMO_CATALOG[kind] || []); });
  });
})();
