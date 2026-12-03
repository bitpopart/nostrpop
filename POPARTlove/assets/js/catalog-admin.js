/* Stickers / Prints editor for the admin page.
   PopartCatalogAdmin.mount(container, kind, { load, save }) with the same idea as the events editor. */
(function () {
  function el(tag, cls, text) { var e = document.createElement(tag); if (cls) e.className = cls; if (text) e.textContent = text; return e; }
  function field(label, control) { var w = el("label", "ev-field"); w.appendChild(el("span", "", label)); w.appendChild(control); return w; }
  function input(type, ph) { var i = document.createElement("input"); i.type = type; if (ph) i.placeholder = ph; return i; }
  function say(m, text, bad) { m.textContent = text; m.style.color = bad ? "var(--red)" : "var(--teal)"; }
  function shrink(file) {
    return new Promise(function (resolve, reject) {
      var url = URL.createObjectURL(file), img = new Image();
      img.onload = function () {
        var w = Math.min(800, img.naturalWidth), h = Math.round(img.naturalHeight * w / img.naturalWidth);
        var c = document.createElement("canvas"); c.width = w; c.height = h;
        c.getContext("2d").drawImage(img, 0, 0, w, h);
        URL.revokeObjectURL(url);
        resolve(c.toDataURL("image/webp", 0.82).split(",")[1]);
      };
      img.onerror = function () { URL.revokeObjectURL(url); reject(new Error("bad image")); };
      img.src = url;
    });
  }
  function imgSrc(it) {
    if (it._img) return "data:image/webp;base64," + it._img;
    return it.image ? "/api/event-image?id=" + encodeURIComponent(it.id) + "&v=" + (it.imv || 0) : "";
  }

  function mount(root, kind, api) {
    var free = kind === "free", shop = kind === "shop";
    var one = free ? "download" : shop ? "product" : kind === "stickers" ? "sticker" : "print", label = free ? "Free downloads" : shop ? "Shop products" : kind === "stickers" ? "Stickers" : "Prints";
    var noun = free ? "downloads" : shop ? "products" : kind;
    var list = [], editing = null, dirty = false, armed = null, pending = null;
    root.innerHTML = "";
    var head = el("div", "section-head");
    var hd = el("div"); hd.appendChild(el("h2", "", label)); hd.appendChild(el("p", "", free ? "Upload free files for the Free downloads page: PDFs, pictures, zip files, music, anything up to 20 MB." : shop ? "Add products for the Shop page. Paste the product link from Redbubble or any other shop and press Get picture and name, or upload your own picture. Tick collections to show a product on a collection page." : "Add " + kind + ". Paste the link of the product on the shop that sells it (Redbubble or another) and press Get picture and name, or upload your own picture. Press Available or Coming soon on an item to switch it."));
    var saveBtn = el("button", "btn", "Save " + noun); saveBtn.type = "button";
    head.appendChild(hd); head.appendChild(saveBtn); root.appendChild(head);
    var msg = el("p", "form-msg"); msg.setAttribute("role", "status"); root.appendChild(msg);

    var form = el("form", "panel ev-form"); form.noValidate = true;
    var title = input("text", "Name"), price = input("text", "Price, e.g. 4.50 EUR (optional)"), link = input("url", free ? "Shop link https:// (optional)" : "https://www.redbubble.com/shop/ap/184032134");
    var desc = document.createElement("textarea"); desc.rows = 3; desc.placeholder = "A line or two (optional)";
    var status = document.createElement("select");
    (shop ? [["available", "Available"], ["coming-soon", "Coming soon"]] : [["coming-soon", "Coming soon"], ["available", "Available"]]).forEach(function (o) { var op = document.createElement("option"); op.value = o[0]; op.textContent = o[1]; status.appendChild(op); });
    var file = input("file"); file.accept = "image/*";
    var preview = document.createElement("img"); preview.alt = ""; preview.hidden = true; preview.className = "ev-preview";
    var drop = el("button", "btn ghost", "Remove picture"); drop.type = "button"; drop.hidden = true;
    var cat = input("text", "Wallpapers, Coloring, Cards, Music..."); cat.setAttribute("list", "cat-list");
    var catList = document.createElement("datalist"); catList.id = "cat-list";
    ["Wallpapers", "Coloring pages", "Printables", "Cards", "Stickers", "Music", "Other"].forEach(function (n) { var o = document.createElement("option"); o.value = n; catList.appendChild(o); });
    var dl = input("file"); var dlInfo = el("p", "form-msg");
    var dig = document.createElement("select");
    [["", "No digital file"], ["free", "Free download"], ["paid", "Paid download (buyer needs a code)"]].forEach(function (o) { var op = document.createElement("option"); op.value = o[0]; op.textContent = o[1]; dig.appendChild(op); });
    var grid = el("div", "ev-grid");
    (free ? [["Name", title], ["Category", cat]] : shop ? [["Product link or Stripe Payment Link (where people buy it)", link], ["Name", title], ["Status", status], ["Price", price]] : [["Product link or Stripe Payment Link (where people buy it, optional)", link], ["Name", title], ["Status", status], ["Price", price], ["Digital file to print at home", dig]]).forEach(function (p) { grid.appendChild(field(p[0], p[1])); });
    var h3 = el("h3", "", "Add a " + one);
    form.appendChild(h3); form.appendChild(grid);
    var pull = el("button", "btn yellow", "Get picture and name from the link"); pull.type = "button"; var pullMsg = el("p", "form-msg"); pullMsg.setAttribute("role", "status");
    if (!free) { form.appendChild(pull); form.appendChild(pullMsg); }
    form.appendChild(field("Description", desc));
    if (!shop) { form.appendChild(catList); form.appendChild(field(free ? "File to download" : "Digital file (PDF, PNG, zip) people print at home", dl)); form.appendChild(dlInfo); }
    var sel = {}, chips = el("div", "coll-form-chips"), chipField = field("Add to collections", chips);
    function renderChips() {
      var cc = api.collections ? api.collections() : null; chips.innerHTML = "";
      if (!cc || !cc.list().length) { chipField.hidden = true; return; }
      chipField.hidden = false;
      cc.list().forEach(function (c) {
        var l = el("label", "coll-chip"), cb = document.createElement("input"); cb.type = "checkbox"; cb.checked = !!sel[c.id];
        cb.addEventListener("change", function () { sel[c.id] = cb.checked; });
        l.appendChild(cb); l.appendChild(document.createTextNode(" " + c.name)); chips.appendChild(l);
      });
    }
    form.appendChild(chipField);
    form.appendChild(field(free ? "Thumbnail picture" : "Or upload your own picture (replaces the pulled one)", file)); form.appendChild(preview); form.appendChild(drop);
    var actions = el("div", "ev-actions");
    var add = el("button", "btn", "Add " + one); add.type = "submit";
    var cancel = el("button", "btn ghost", "Cancel edit"); cancel.type = "button"; cancel.hidden = true;
    actions.appendChild(add); actions.appendChild(cancel); form.appendChild(actions); root.appendChild(form);
    var box = el("div", "ev-list"); root.appendChild(box);

    // every add, edit and delete is saved straight away; the button only appears when a save failed
    var version = 0, running = null, loaded = false;
    saveBtn.textContent = "Try saving again"; saveBtn.hidden = true;
    function doSave() {
      if (!loaded) { say(msg, "The saved list is not loaded, so nothing was saved. Reload the admin and try again.", true); return Promise.reject(new Error("not loaded")); }
      if (running) return running;
      var v = version; say(msg, "Saving...", false);
      running = api.save(list).then(function (saved) {
        running = null;
        if (v !== version) return doSave();
        list = saved; dirty = false; saveBtn.hidden = true; draw(); say(msg, "Saved. The page shows the changes within a minute."); if (api.saved) api.saved(saved);
      }, function (err) {
        running = null; saveBtn.hidden = false;
        say(msg, "Could not save the " + noun + "" + (err && err.message ? " (" + err.message + ")" : "") + ". Check the links and dates, or sign in again, then press Try saving again.", true);
        throw err;
      });
      return running;
    }
    saveBtn.addEventListener("click", function () { doSave().catch(function () {}); });
    function mark() { dirty = true; version++; doSave().catch(function () {}); }
    function resetForm() { editing = null; pending = null; pendingFile = null; dlInfo.textContent = ""; form.reset(); preview.hidden = true; drop.hidden = true; cancel.hidden = true; add.textContent = "Add " + one; h3.textContent = "Add a " + one; sel = {}; renderChips(); }
    function showPreview(src) { preview.hidden = !src; if (src) preview.src = src; drop.hidden = !src; }
    file.addEventListener("change", function () {
      if (!file.files[0]) return;
      shrink(file.files[0]).then(function (b64) { pending = { b64: b64 }; showPreview("data:image/webp;base64," + b64); }).catch(function () { say(msg, "That file is not a picture.", true); });
    });
    drop.addEventListener("click", function () { pending = { clear: true }; file.value = ""; showPreview(""); });
    var pendingFile = null;
    function size(n) { return n > 1048576 ? (n / 1048576).toFixed(1) + " MB" : Math.max(1, Math.round(n / 1024)) + " KB"; }
    dl.addEventListener("change", function () {
      var f = dl.files[0]; if (!f) return;
      if (f.size > 20 * 1024 * 1024) { dl.value = ""; pendingFile = null; say(dlInfo, "That file is bigger than 20 MB.", true); return; }
      pendingFile = f; say(dlInfo, f.name + " (" + size(f.size) + ")", false);
    });
    cancel.addEventListener("click", resetForm);
    function b64Blob(b64, type) { var bin = atob(b64), n = bin.length, u = new Uint8Array(n); for (var i = 0; i < n; i++) u[i] = bin.charCodeAt(i); return new Blob([u], { type: type || "image/jpeg" }); }
    pull.addEventListener("click", function () {
      var u = link.value.trim();
      if (!/^https:\/\//i.test(u)) { say(pullMsg, "Paste the product link first. It must start with https://", true); return; }
      pull.disabled = true; say(pullMsg, "Reading the page...", false);
      api.lookup(u).then(function (r) {
        if (r.title && !title.value.trim()) title.value = r.title;
        if (r.price && !price.value.trim()) price.value = r.price;
        if (r.description && !desc.value.trim()) desc.value = r.description;
        if (!editing && !shop && status.value === "coming-soon") status.value = "available";
        if (!r.image) { say(pullMsg, r.error || "No picture found. Upload one yourself.", true); return; }
        return shrink(b64Blob(r.image, r.imageType)).then(function (b) {
          pending = { b64: b }; file.value = ""; showPreview("data:image/webp;base64," + b);
          say(pullMsg, "Got the picture" + (r.title ? " and the name" : "") + ". Check them, then press " + (editing ? "Update " : "Add ") + one + ".", false);
        });
      }).catch(function (e) { say(pullMsg, (e && e.message && e.message !== "bad image" ? e.message : "Could not read that link.") + " Upload the picture yourself.", true); })
        .then(function () { pull.disabled = false; });
    });

    form.addEventListener("submit", function (e) {
      e.preventDefault();
      if (!title.value.trim()) { say(msg, "Fill in the name.", true); return; }
      if ((free || dig.value) && !pendingFile && !(editing && list.filter(function (x) { return x.id === editing; })[0].file)) { say(msg, "Choose the file people can download.", true); return; }
      if (shop && !link.value.trim() && !(pending && pending.b64) && !(editing && list.filter(function (x) { return x.id === editing; })[0].image)) { say(msg, "Add a product link or upload a picture.", true); return; }
      if (link.value.trim() && !/^https:\/\//i.test(link.value.trim())) { say(msg, "The link must start with https://", true); return; }
      var it = editing ? list.filter(function (x) { return x.id === editing; })[0] : { id: (shop ? "m" : kind.slice(0, 1)) + Date.now().toString(36), image: false, imv: 0 };
      it.title = title.value.trim(); it.description = desc.value.trim();
      if (free) { it.status = "available"; it.price = ""; it.url = ""; it.category = cat.value.trim(); it.digital = ""; }
      else if (shop) { it.status = status.value; it.price = price.value.trim(); it.url = link.value.trim(); it.digital = ""; }
      else { it.status = status.value; it.price = price.value.trim(); it.url = link.value.trim(); it.digital = dig.value; }
      if (pendingFile) { it._file = pendingFile; it.file = true; it.fname = pendingFile.name; it.size = pendingFile.size; it.ftype = pendingFile.type || ""; }
      if (pending && pending.b64) { it._img = pending.b64; it.image = true; }
      else if (pending && pending.clear) { delete it._img; it.image = false; }
      if (!editing) { if (shop && !it.status) it.status = "available"; list.unshift(it); }
      var cc = api.collections ? api.collections() : null;
      if (cc) cc.list().forEach(function (c) { var want = !!sel[c.id]; if (cc.hasRef(c.id, kind, it.id) !== want) cc.toggleRef(c.id, kind, it.id, want); });
      resetForm(); mark(); draw();
    });

    function draw() {
      box.innerHTML = "";
      box.appendChild(el("h3", "", label + " (" + list.length + ")"));
      if (!list.length) box.appendChild(el("p", "notice", free ? "Nothing here yet. Add your first free download." : "Nothing here yet. The draft designs show on the page until you add your first " + one + "."));
      list.forEach(function (it) {
        var row = el("div", "ev-row"), src = imgSrc(it);
        if (src) { var th = document.createElement("img"); th.src = src; th.alt = ""; th.className = "ev-thumb"; row.appendChild(th); }
        var info = el("div", "ev-info");
        info.appendChild(el("strong", "", it.title));
        info.appendChild(el("span", "", free ? (it.category || "No category") + " \u00b7 " + (it.fname || "") + (it.size ? " (" + size(it.size) + ")" : "") : (it.price ? it.price + " \u00b7 " : "") + (it.url ? "has shop link" : "no shop link") + (it.digital === "free" ? " \u00b7 free digital file" : it.digital === "paid" ? " \u00b7 paid digital file" : "")));
        row.appendChild(info);
        var btns = el("div", "ev-btns");
        var st = el("button", "btn " + (it.status === "available" ? "" : "ghost"), it.status === "available" ? "Available" : "Coming soon"); st.type = "button";
        st.setAttribute("aria-label", "Switch status, now " + st.textContent);
        st.addEventListener("click", function () { it.status = it.status === "available" ? "coming-soon" : "available"; mark(); draw(); });
        var ed = el("button", "btn ghost", "Edit"); ed.type = "button";
        ed.addEventListener("click", function () {
          editing = it.id; pending = null; file.value = "";
          sel = {}; var cc = api.collections ? api.collections() : null; if (cc) cc.list().forEach(function (k) { sel[k.id] = cc.hasRef(k.id, kind, it.id); }); renderChips();
          title.value = it.title; status.value = it.status; price.value = it.price || ""; link.value = it.url || ""; desc.value = it.description || ""; cat.value = it.category || ""; dig.value = it.digital || ""; dl.value = ""; dlInfo.textContent = it.fname ? "Current file: " + it.fname + ". Choose a file only to replace it." : "";
          showPreview(imgSrc(it)); cancel.hidden = false; add.textContent = "Update " + one; h3.textContent = "Edit " + one;
          form.scrollIntoView({ behavior: "smooth", block: "center" });
        });
        var del = el("button", "btn ghost", armed === it.id ? "Sure? Delete" : "Delete"); del.type = "button";
        del.addEventListener("click", function () {
          if (armed !== it.id) { armed = it.id; draw(); return; }
          armed = null; list = list.filter(function (x) { return x.id !== it.id; }); if (editing === it.id) resetForm(); mark(); draw();
        });
        if (!free) btns.appendChild(st);
        btns.appendChild(ed); btns.appendChild(del);
        if (it.digital === "paid" && api.codes) {
          var cb = el("button", "btn ghost", "Download codes"); cb.type = "button"; btns.insertBefore(cb, ed);
          var panel = el("div", "ev-codes"); panel.hidden = true;
          var n = input("number"); n.value = "1"; n.min = "1"; n.max = "50";
          var u = input("number"); u.value = "3"; u.min = "1"; u.max = "20";
          var go = el("button", "btn", "Make codes"); go.type = "button";
          var out = document.createElement("textarea"); out.rows = 3; out.readOnly = true; out.hidden = true;
          var cm = el("p", "form-msg");
          panel.appendChild(field("How many codes", n)); panel.appendChild(field("Downloads per code", u)); panel.appendChild(go); panel.appendChild(cm); panel.appendChild(out);
          cb.addEventListener("click", function () { panel.hidden = !panel.hidden; });
          go.addEventListener("click", function () {
            say(cm, "Making codes...", false);
            api.codes(it.id, Number(n.value), Number(u.value)).then(function (codes) {
              out.value = codes.map(function (x) { return x.slice(0, 4) + "-" + x.slice(4, 8) + "-" + x.slice(8); }).join("\n"); out.hidden = false; out.select();
              say(cm, codes.length + " code(s) made. Copy them now and send one to each buyer. They are not shown again.", false);
            }).catch(function () { say(cm, "Could not make codes. Wait until the item is saved, then try again.", true); });
          });
          row.appendChild(btns); row.appendChild(panel); box.appendChild(row); return;
        }
        row.appendChild(btns); box.appendChild(row);
      });
    }

    window.addEventListener("beforeunload", function (e) { if (dirty) { e.preventDefault(); e.returnValue = ""; } });
    renderChips();
    api.load().then(function (l) { list = l; loaded = true; draw(); }).catch(function () { list = []; draw(); say(msg, "Could not load the list.", true); });
    return { refresh: renderChips };
  }
  window.PopartCatalogAdmin = { mount: mount };
})();
