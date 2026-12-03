/* Page headers editor for the admin page: change the title, tagline and picture of every page header.
   PopartHeadersAdmin.mount(container, { pages, load, save }) */
(function () {
  function el(tag, cls, text) { var e = document.createElement(tag); if (cls) e.className = cls; if (text) e.textContent = text; return e; }
  function field(label, control) { var w = el("label", "ev-field"); w.appendChild(el("span", "", label)); w.appendChild(control); return w; }
  function say(m, text, bad) { m.textContent = text; m.style.color = bad ? "var(--red)" : "var(--teal)"; }
  function shrink(file) {
    return new Promise(function (resolve, reject) {
      var url = URL.createObjectURL(file), img = new Image();
      img.onload = function () {
        var w = Math.min(1600, img.naturalWidth), h = Math.round(img.naturalHeight * w / img.naturalWidth);
        var c = document.createElement("canvas"); c.width = w; c.height = h;
        c.getContext("2d").drawImage(img, 0, 0, w, h);
        URL.revokeObjectURL(url);
        var q = 0.82, out = "";
        do { out = c.toDataURL("image/webp", q).split(",")[1]; q -= 0.12; } while (out.length > 390000 && q > 0.3);
        out.length > 390000 ? reject(new Error("big")) : resolve(out);
      };
      img.onerror = function () { URL.revokeObjectURL(url); reject(new Error("bad image")); };
      img.src = url;
    });
  }

  function mount(root, api) {
    var state = {}, rows = [];
    root.appendChild(el("h2", "", "Page headers"));
    root.appendChild(el("p", "", "Change the title, the line under it and the picture at the top of each page. Leave a field as it is to keep the original. The header of a collection is changed in Collections, with the Edit header button."));
    var saveBtn = el("button", "btn", "Save headers"); saveBtn.type = "button";
    var msg = el("p", "form-msg"); msg.setAttribute("role", "status");
    var bar = el("div", "form-actions"); bar.appendChild(saveBtn); root.appendChild(bar); root.appendChild(msg);
    var list = el("div", "ev-list"); root.appendChild(list);

    function build(pages, saved) {
      list.innerHTML = ""; rows = [];
      pages.forEach(function (pg) {
        var cur = saved[pg.key] || {};
        var st = { key: pg.key, def: pg, img: !!cur.img, imv: cur.imv || 0, b64: null };
        var row = el("div", "panel"); row.style.marginBottom = "1rem";
        row.appendChild(el("h3", "", pg.name + "  (/" + pg.key + "/)"));
        var title = document.createElement("input"); title.type = "text"; title.maxLength = 80; title.value = cur.title || pg.title;
        var text = document.createElement("input"); text.type = "text"; text.maxLength = 300; text.value = cur.text || pg.text;
        var file = document.createElement("input"); file.type = "file"; file.accept = "image/*";
        var prev = document.createElement("img"); prev.alt = ""; prev.style.cssText = "display:block;max-width:100%;max-height:120px;border-radius:8px;margin:.4rem 0";
        function showPrev() { var src = st.b64 ? "data:image/webp;base64," + st.b64 : st.img ? "/api/event-image?id=g-" + encodeURIComponent(pg.key) + "&v=" + st.imv : ""; prev.hidden = !src; if (src) prev.src = src; }
        showPrev();
        file.addEventListener("change", function () {
          if (!file.files[0]) return;
          shrink(file.files[0]).then(function (b) { st.b64 = b; st.img = true; showPrev(); doSave(); })
            .catch(function (e) { say(msg, e.message === "big" ? "That picture is too big, use a smaller one." : "That file is not a picture.", true); });
        });
        var rm = el("button", "btn ghost", "Remove picture"); rm.type = "button";
        rm.addEventListener("click", function () { st.b64 = null; st.img = false; file.value = ""; showPrev(); doSave(); });
        var rs = el("button", "btn ghost", "Back to original"); rs.type = "button";
        rs.addEventListener("click", function () { title.value = pg.title; text.value = pg.text; st.b64 = null; st.img = false; file.value = ""; showPrev(); doSave(); });
        row.appendChild(field("Title", title)); row.appendChild(field("Line under the title", text));
        row.appendChild(field("Header picture (wide, optional)", file)); row.appendChild(prev);
        var acts = el("div", "form-actions"); acts.appendChild(rm); acts.appendChild(rs); row.appendChild(acts);
        list.appendChild(row);
        st.read = function () { return { title: title.value.trim() === pg.title ? "" : title.value.trim(), text: text.value.trim() === pg.text ? "" : text.value.trim() }; };
        rows.push(st);
      });
    }

    // changes are saved straight away; the button only appears when a save failed
    var again = false, busy = false;
    saveBtn.textContent = "Try saving again"; saveBtn.hidden = true;
    async function doSave() {
      if (busy) { again = true; return; }
      busy = true; say(msg, "Saving...", false);
      try {
        do {
          again = false;
          var out = {};
          for (var i = 0; i < rows.length; i++) {
            var st = rows[i], v = st.read(), b = st.b64;
            if (b) { await api.putImage(st.key, b); st.imv = Date.now(); if (st.b64 === b) st.b64 = null; }
            if (v.title || v.text || st.img) out[st.key] = { title: v.title, text: v.text, img: st.img, imv: st.imv };
          }
          await api.save(out);
        } while (again);
        saveBtn.hidden = true; say(msg, "Saved. The pages show the new headers within a minute.", false);
      } catch (e) { saveBtn.hidden = false; say(msg, "Could not save (" + (e && e.message ? e.message : "error") + ").", true); }
      busy = false;
    }
    saveBtn.addEventListener("click", doSave);
    list.addEventListener("change", function (e) { if (e.target.type !== "file") doSave(); });

    Promise.all([api.pages(), api.load()]).then(function (r) { build(r[0], r[1] || {}); })
      .catch(function () { say(msg, "Could not load the pages.", true); });
  }
  window.PopartHeadersAdmin = { mount: mount };
})();
