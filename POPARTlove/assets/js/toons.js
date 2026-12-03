/* POPtoons page: open the character named in the address (/poptoons/#toot) and switch pictures. */
(function () {
  function show() {
    var d = document.getElementById(location.hash.slice(1));
    if (d && d.classList.contains("toon")) { d.open = true; d.scrollIntoView({ block: "start" }); }
  }
  document.addEventListener("click", function (e) {
    var b = e.target.closest(".toon-vars button"); if (!b) return;
    var art = b.closest(".toon-art");
    art.querySelector(".toon-big").src = b.getAttribute("data-src");
    art.querySelectorAll(".toon-vars button").forEach(function (x) { x.setAttribute("aria-pressed", x === b ? "true" : "false"); });
  });
  document.addEventListener("toggle", function (e) {
    var d = e.target; if (!d.classList || !d.classList.contains("toon") || !d.open) return;
    document.querySelectorAll("details.toon[open]").forEach(function (o) { if (o !== d) o.open = false; });
    if (location.hash !== "#" + d.id) history.replaceState(null, "", "#" + d.id);
    d.scrollIntoView({ block: "nearest" });
  }, true);
  window.addEventListener("hashchange", show);
  show();
})();
